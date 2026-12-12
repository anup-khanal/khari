#include <Arduino.h>
#include <WiFi.h>
#include <ArduinoJson.h>
#include <esp_lcd_panel_rgb.h>
#include "net.h"
#include <esp32_smartdisplay.h>

#include <map>

extern "C" const uint8_t* st7262_framebuffer(void);
extern "C" void st7262_refill_stats(uint32_t*, uint32_t*, uint32_t*, uint32_t*);
extern "C" void st7262_set_preload(bool);
extern "C" uint32_t st7262_redirects(void);
extern "C" void st7262_gap_stats(uint32_t*, uint32_t*);
extern "C" void st7262_flush_stats(uint32_t*, uint32_t*, uint32_t*, uint32_t*);

// Debug actions, from serial or as {"type":"debug","do":...} from the Mac over Wi-Fi
// (opening the serial port restarts the board, which hides a glitch in progress).
// Replies are printed and sent to the Mac as {"type":"log","text":...}.
static void debug_reply(const char* text) {
  Serial.println(text);
  JsonDocument doc;
  doc["type"] = "log";
  doc["text"] = text;
  net_send(doc);
}

static void debug_action(const char* what) {
  char buf[260];
  auto panel = static_cast<esp_lcd_panel_handle_t>(lv_display_get_user_data(lv_display_get_default()));
  if (strcmp(what, "redraw") == 0) {
    lv_obj_invalidate(lv_screen_active());
    lv_obj_invalidate(lv_layer_top());
    debug_reply("redrew the whole screen");
  } else if (strcmp(what, "stats") == 0) {
    uint32_t fills, slow, skips, max_pct, flushes, px, y1, y2;
    st7262_refill_stats(&fills, &slow, &skips, &max_pct);
    st7262_flush_stats(&flushes, &px, &y1, &y2);
    snprintf(buf, sizeof buf, "up %lus; refills %lu, slow %lu, skipped %lu, slowest %lu%%; redraws %lu (%lu px); "
             "refills put back in the right buffer %lu",
             (unsigned long)(millis() / 1000), (unsigned long)fills, (unsigned long)slow, (unsigned long)skips,
             (unsigned long)max_pct, (unsigned long)flushes, (unsigned long)px, (unsigned long)st7262_redirects());
    debug_reply(buf);
  } else if (strcmp(what, "preload_on") == 0 || strcmp(what, "preload_off") == 0) {
    st7262_set_preload(what[9] == 'n');
    debug_reply(what);
  } else if (strncmp(what, "pclk", 4) == 0) {  // "pclk16": pixel clock in MHz
    const int mhz = atoi(what + 4);
    snprintf(buf, sizeof buf, "pixel clock %d MHz: %d", mhz, (int)esp_lcd_rgb_panel_set_pclk(panel, mhz * 1000000));
    debug_reply(buf);
  } else if (strcmp(what, "panel_restart") == 0) {
    snprintf(buf, sizeof buf, "panel restart: %d", (int)esp_lcd_rgb_panel_restart(panel));
    debug_reply(buf);
  } else {
    debug_reply("unknown debug action");
  }
}


#include <string>

#include "images.h"
#include "net.h"
#include "ui.h"

static uint32_t g_last_tick;

static void on_press(const char* id) {
  Serial.printf("press: %s\n", id);
  if (!net_send_press(id)) ui_toast("Not connected to your Mac");
}

static void on_image_request(const char* key) {
  JsonDocument doc;
  doc["type"] = "get_image";
  doc["key"] = key;
  net_send(doc);
}

static void handle(JsonObjectConst doc);

// One message, then any bundled in its "also" array (the Mac puts the time, weather
// and button states in its reply to hello, so they arrive with the layout).
static void on_message(JsonDocument& doc) {
  JsonObjectConst root = doc.as<JsonObjectConst>();
  handle(root);
  for (JsonObjectConst extra : root["also"].as<JsonArrayConst>()) handle(extra);
}

static void handle(JsonObjectConst doc) {
  const char* type = doc["type"] | "";
  if (strcmp(type, "layout") == 0) {
    ui_apply_layout(doc["pages"].as<JsonArrayConst>());
    ui_set_logo(doc["logo"] | "");
    ui_set_sleep_after(doc["sleep_after"] | 0);
  } else if (strcmp(type, "state") == 0) {
    JsonObjectConst states = doc["states"].as<JsonObjectConst>();
    for (JsonPairConst kv : states) ui_set_active(kv.key().c_str(), kv.value().as<bool>());
  } else if (strcmp(type, "image") == 0) {
    // Images arrive in parts (the WebSocket library caps a message at 15 KB).
    static std::map<std::string, String> pending;
    const std::string key = doc["key"] | "";
    const int part = doc["part"] | 1;
    const int parts = doc["parts"] | 1;
    String& buf = pending[key];
    if (part == 1) buf = "";
    buf += doc["data"] | "";
    if (part < parts) return;
    if (images_store_base64(key.c_str(), buf.c_str())) {
      ui_image_ready(key.c_str());
    } else {
      Serial.printf("image %s: decode failed\n", key.c_str());
    }
    pending.erase(key);
  } else if (strcmp(type, "weather") == 0) {
    ui_set_weather(doc["icon"] | "cloud", doc["color"] | "", doc["temp"] | "", doc["detail"] | "");
  } else if (strcmp(type, "time") == 0) {
    ui_set_time(doc["epoch"].as<int64_t>(), doc["offset"] | 0, doc["h24"] | false);
  } else if (strcmp(type, "widget") == 0) {
    ui_set_widget(doc["id"] | "", doc);
  } else if (strcmp(type, "debug") == 0) {
    debug_action(doc["do"] | "");
  } else if (strcmp(type, "sleep") == 0) {
    ui_sleep();
  } else if (strcmp(type, "toast") == 0) {
    ui_toast(doc["text"] | "");
  }
}

void setup() {
  Serial.begin(115200);
  Serial.println("\n[khari] starting");

  smartdisplay_init();  // display, backlight, GT911 touch and LVGL
  smartdisplay_lcd_set_backlight(1.0f);

  ui_init(on_press, on_image_request);
  net_begin(on_message, ui_set_status);

  g_last_tick = millis();
  Serial.printf("[khari] ready, PSRAM free: %u\n", ESP.getFreePsram());
}

void loop() {
  // Over serial: 'P' switches to the next page (as a swipe would); 'S' sends a
  // screenshot (tools/screenshot.py): "SHOT 800x480\n" then the raw RGB565 pixels.
  if (Serial.available()) {
    const int c = Serial.read();
    if (c == 'P') {
      ui_debug_next_page();
    } else if (c == 'H') {
      uint32_t fills, slow, skips, max_pct;
      st7262_refill_stats(&fills, &slow, &skips, &max_pct);
      uint32_t late, gap_pct;
      st7262_gap_stats(&late, &gap_pct);
      Serial.printf("refill starts: late %lu, longest gap %lu%% of a refill period\n",
                    (unsigned long)late, (unsigned long)gap_pct);
      uint32_t flushes, px, y1, y2;
      st7262_flush_stats(&flushes, &px, &y1, &y2);
      Serial.printf("redraws: %lu flushes, %lu pixels, rows %lu-%lu\n", (unsigned long)flushes,
                    (unsigned long)px, (unsigned long)(flushes ? y1 : 0), (unsigned long)y2);
      Serial.printf("refills: %lu, slow %lu, skipped %lu, slowest %lu%% of the time allowed\n",
                    (unsigned long)fills, (unsigned long)slow, (unsigned long)skips, (unsigned long)max_pct);
      Serial.printf("up %lus, internal free %u (largest %u), PSRAM free %u (largest %u)\n",
                    (unsigned long)(millis() / 1000),
                    heap_caps_get_free_size(MALLOC_CAP_INTERNAL), heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                    heap_caps_get_free_size(MALLOC_CAP_SPIRAM), heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
    } else if (c == 'L' || c == 'M') {  // Wi-Fi transmit power low / max
      WiFi.setTxPower(c == 'L' ? WIFI_POWER_8_5dBm : WIFI_POWER_19_5dBm);
      Serial.printf("wifi tx power %s (%d)\n", c == 'L' ? "low" : "max", (int)WiFi.getTxPower());
    } else if (c == 'W' || c == 'w') {  // Wi-Fi power saving on / off
      WiFi.setSleep(c == 'W');
      Serial.printf("wifi power saving %s\n", c == 'W' ? "on" : "off");
    } else if (c >= '1' && c <= '5') {  // pixel clock: 1=10, 2=12, 3=14 (normal), 4=16, 5=18 MHz
      char what[8];
      snprintf(what, sizeof what, "pclk%d", 10 + (c - '1') * 2);
      debug_action(what);
    } else if (c == 'R') {
      debug_action("panel_restart");
    } else if (c == 'I') {
      debug_action("redraw");
    } else if (c == 'K' || c == 'k') {
      st7262_set_preload(c == 'K');
      Serial.printf("preload %s\n", c == 'K' ? "on" : "off");
    } else if (c == 'S') {
      Serial.printf("SHOT %dx%d\n", DISPLAY_WIDTH, DISPLAY_HEIGHT);
      Serial.write(st7262_framebuffer(), DISPLAY_WIDTH * DISPLAY_HEIGHT * 2);
      Serial.flush();
    }
  }

  const uint32_t now = millis();
  lv_tick_inc(now - g_last_tick);
  g_last_tick = now;

  net_loop();
  lv_timer_handler();
  delay(2);
}
