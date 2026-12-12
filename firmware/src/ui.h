#pragma once
#include <ArduinoJson.h>

using PressHandler = void (*)(const char* id);
using ImageRequestHandler = void (*)(const char* key);

// Builds the header and the "connecting" screen.
void ui_init(PressHandler on_press, ImageRequestHandler on_image_request);

// Connection status under the clock. `connected` colors the dot green.
void ui_set_status(const char* text, bool connected);

// Short message that slides down from the top for a couple of seconds.
void ui_toast(const char* text);

// Replaces all pages/buttons. `pages` is the "pages" array of a layout message:
// [{ "name", "buttons": [{ "id", "label", "sub", "sub_active", "icon",
//    "icon_active", "image", "color", "toggle", "widget", "span" }] }]
// A button with "widget": true is a live tile ("span" 1 to 3 buttons wide) filled by ui_set_widget.
void ui_apply_layout(JsonArrayConst pages);

// Logo at the top left of the header: an image key (see images.h), or "" for none.
void ui_set_logo(const char* key);

// Lights a toggle button up (e.g. mic muted) or turns it back off.
void ui_set_active(const char* id, bool active);

// An image for `key` has been decoded (see images.h); tiles waiting on it update.
void ui_image_ready(const char* key);

// Wall-clock time from the Mac: UTC seconds and the local offset in seconds.
void ui_set_time(int64_t utc_epoch, int32_t offset_s, bool h24);

// Weather next to the clock. icon is a Material Symbols name, color "#RRGGBB",
// temp e.g. "72°", detail e.g. "Partly cloudy · H 75° L 60°". Empty temp hides it.
void ui_set_weather(const char* icon, const char* color, const char* temp, const char* detail);

// Live data for a widget tile. Any of: "title", "icon", "value" (big text, shrinks to
// fit), "detail", "progress" (0-100, or -1 to hide the bar), "image" (key, "" for none),
// "list" (up to 3 lines separated by \n, shown instead of value/detail/bar; "" to go back).
void ui_set_widget(const char* id, JsonObjectConst data);

// Turns the screen off (backlight off, black screen) until the next tap, which only wakes it.
void ui_sleep();

// Sleep (as ui_sleep) after this many seconds without a touch; 0 turns it off.
void ui_set_sleep_after(uint32_t seconds);

// Debug: switch to the next page (wraps around), as a swipe would.
void ui_debug_next_page();
