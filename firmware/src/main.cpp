#include <Arduino.h>
#include <esp32_smartdisplay.h>

#include <map>

extern "C" const uint8_t* st7262_framebuffer(void);
extern "C" void st7262_refill_stats(uint32_t*, uint32_t*, uint32_t*, uint32_t*);
extern "C" void st7262_set_preload(bool);
extern "C" void st7262_flush_stats(uint32_t*, uint32_t*, uint32_t*, uint32_t*);

// Debug: redraw the whole screen (serial 'I', or {"type":"debug","do":"redraw"} from the Mac).
static void debug_action(const char* what) {
  if (strcmp(what, "redraw") == 0) {
    lv_obj_invalidate(lv_screen_active());
    lv_obj_invalidate(lv_layer_top());
    Serial.println("debug: redrew the whole screen");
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
