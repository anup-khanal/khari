#include "net.h"

#include <ESPmDNS.h>
#include <WebSocketsClient.h>
#include <Preferences.h>
#include <WiFi.h>

#include <algorithm>
#include <vector>

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Copy include/secrets.example.h to include/secrets.h and fill in your Wi-Fi and Mac details."
#endif

namespace {

enum class Stage { WifiConnecting, Resolving, Socket };

MessageHandler g_on_message = nullptr;
StatusHandler g_on_status = nullptr;
WebSocketsClient g_ws;
Stage g_stage = Stage::WifiConnecting;
bool g_ws_started = false;
bool g_ws_connected = false;
uint32_t g_next_try = 0;
uint32_t g_offline_since = 0;  // Wi-Fi up but Mac unreachable since (0 = connected)

constexpr uint32_t kRejoinAfterMs = 20000;

void status(const char* text, bool ok) {
  Serial.printf("status: %s\n", text);
  if (g_on_status) g_on_status(text, ok);
}

// Mesh routers broadcast one SSID from several access points, and some of them may not
// pass traffic to the Mac. The board remembers the AP it last reached the Mac through,
// tries that one first, then the others from strongest to weakest on each rejoin.
std::vector<String> g_tried;  // BSSIDs tried since the Mac was last reached

void remember_ap() {
  Preferences prefs;
  if (!prefs.begin("net", false)) return;
  uint8_t cur[6];
  memcpy(cur, WiFi.BSSID(), 6);
  uint8_t old[6] = {};
  if (prefs.getBytes("bssid", old, 6) != 6 || memcmp(old, cur, 6) != 0) {
    prefs.putBytes("bssid", cur, 6);
    Serial.printf("remembering AP %s\n", WiFi.BSSIDstr().c_str());
  }
  prefs.end();
}

void join_wifi() {
  uint8_t saved[6] = {};
  bool have_saved = false;
  {
    Preferences prefs;
    if (prefs.begin("net", true)) {
      have_saved = prefs.getBytes("bssid", saved, 6) == 6;
      prefs.end();
    }
  }

  const int n = WiFi.scanNetworks();
  std::vector<int> matches;
  for (int i = 0; i < n; i++) {
    if (WiFi.SSID(i) == WIFI_SSID) matches.push_back(i);
  }
  Serial.printf("wifi scan: %d networks, %u named \"%s\"\n", n, (unsigned)matches.size(), WIFI_SSID);
  std::sort(matches.begin(), matches.end(), [&](int a, int b) {
    const bool sa = have_saved && memcmp(WiFi.BSSID(a), saved, 6) == 0;
    const bool sb = have_saved && memcmp(WiFi.BSSID(b), saved, 6) == 0;
    if (sa != sb) return sa;
    return WiFi.RSSI(a) > WiFi.RSSI(b);
  });
  if (!matches.empty()) {
    auto tried = [](int i) { return std::find(g_tried.begin(), g_tried.end(), WiFi.BSSIDstr(i)) != g_tried.end(); };
    auto it = std::find_if(matches.begin(), matches.end(), [&](int i) { return !tried(i); });
    if (it == matches.end()) {  // tried them all: start over
      g_tried.clear();
      it = matches.begin();
    }
    const int pick = *it;
    g_tried.push_back(WiFi.BSSIDstr(pick));
    uint8_t bssid[6];
    memcpy(bssid, WiFi.BSSID(pick), 6);
    const int32_t ch = WiFi.channel(pick);
    Serial.printf("joining AP %s on ch %ld (%ld dBm)\n", WiFi.BSSIDstr(pick).c_str(), (long)ch,
                  (long)WiFi.RSSI(pick));
    WiFi.scanDelete();
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD, ch, bssid);
  } else {
    WiFi.scanDelete();
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  }
}

void on_ws_event(WStype_t type, uint8_t* payload, size_t length) {
  switch (type) {
    case WStype_CONNECTED: {
      g_ws_connected = true;
      g_offline_since = 0;
      g_tried.clear();
      remember_ap();
      status("Connected", true);
      g_ws.sendTXT("{\"type\":\"hello\",\"device\":\"jc8048w550c\",\"version\":1}");
      break;
    }
    case WStype_DISCONNECTED:
      if (g_ws_connected) status("Mac helper offline", false);
      if (g_ws_connected || !g_offline_since) g_offline_since = millis();
      g_ws_connected = false;
      break;
    case WStype_TEXT: {
      if (length == 0) break;
      JsonDocument doc;
      if (deserializeJson(doc, payload, length) == DeserializationError::Ok && g_on_message) {
        g_on_message(doc);
      }
      break;
    }
    default:
      break;
  }
}

// MAC_HOST may be an IP ("192.168.1.20") or a Bonjour name ("my-mac.local").
bool resolve_host(String& out) {
  String host = MAC_HOST;
  if (!host.endsWith(".local")) {
    out = host;
    return true;
  }
  static bool mdns_started = false;
  if (!mdns_started) mdns_started = MDNS.begin("khari");
  IPAddress ip = MDNS.queryHost(host.substring(0, host.length() - 6), 2000);
  if (ip == IPAddress()) return false;
  out = ip.toString();
  return true;
}

}  // namespace

void net_begin(MessageHandler on_message, StatusHandler on_status) {
  g_on_message = on_message;
  g_on_status = on_status;
  // Don't save Wi-Fi settings to flash on every join (as in Pocket Pal): while flash is
  // written the panel can't be refilled and the screen glitches.
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);  // lower latency on button presses
  WiFi.setHostname("khari");

  join_wifi();
}

void net_loop() {
  const uint32_t now = millis();

  if (WiFi.status() != WL_CONNECTED) {
    if (g_stage != Stage::WifiConnecting) {
      status("Wi-Fi lost", false);
      if (g_ws_started) g_ws.disconnect();
      g_ws_started = g_ws_connected = false;
      g_stage = Stage::WifiConnecting;
    }
    return;  // WiFi reconnects on its own
  }

  if (g_stage == Stage::WifiConnecting) {
    g_stage = Stage::Resolving;
    g_next_try = 0;
    status("Finding Mac", false);
    Serial.printf("wifi: ip %s gw %s bssid %s rssi %ld\n", WiFi.localIP().toString().c_str(),
                  WiFi.gatewayIP().toString().c_str(), WiFi.BSSIDstr().c_str(), (long)WiFi.RSSI());
  }

  if (g_stage == Stage::Resolving && now >= g_next_try) {
    String ip;
    if (resolve_host(ip)) {
      Serial.printf("Mac helper at ws://%s:%d/ws\n", ip.c_str(), MAC_PORT);
      g_ws.begin(ip, MAC_PORT, "/ws");
      g_ws.onEvent(on_ws_event);
      g_ws.setReconnectInterval(3000);
      g_ws_started = true;
      g_stage = Stage::Socket;
      status("Connecting", false);
    } else {
      status("Mac not found", false);
      g_next_try = now + 5000;
    }
  }

  if (g_ws_started) g_ws.loop();

  // Wi-Fi is up but the Mac has been unreachable for a while: rejoin (maybe another AP).
  if (g_stage == Stage::Socket && !g_ws_connected) {
    if (!g_offline_since) g_offline_since = now;
    if (now - g_offline_since > kRejoinAfterMs) {
      status("Rejoining Wi-Fi", false);
      g_ws.disconnect();
      g_ws_started = false;
      g_offline_since = 0;
      g_stage = Stage::WifiConnecting;
      WiFi.disconnect();
      join_wifi();
    }
  }
}

bool net_send_press(const char* id) {
  if (!g_ws_connected) return false;
  JsonDocument doc;
  doc["type"] = "press";
  doc["id"] = id;
  String out;
  serializeJson(doc, out);
  return g_ws.sendTXT(out);
}

bool net_send(JsonDocument& doc) {
  if (!g_ws_connected) return false;
  String out;
  serializeJson(doc, out);
  return g_ws.sendTXT(out);
}
