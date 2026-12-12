#pragma once
#include <ArduinoJson.h>

using MessageHandler = void (*)(JsonDocument& doc);
using StatusHandler = void (*)(const char* text, bool connected);

// Connects to Wi-Fi, then keeps a WebSocket open to the Mac helper.
void net_begin(MessageHandler on_message, StatusHandler on_status);
void net_loop();

// Sends {"type":"press","id":...}. Returns false when not connected.
bool net_send_press(const char* id);

// Sends a JSON document as-is. Returns false when not connected.
bool net_send(JsonDocument& doc);
