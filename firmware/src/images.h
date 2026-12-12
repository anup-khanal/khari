#pragma once
#include <lvgl.h>

// Cache of button images (app icons etc.) sent by the Mac as base64 BMP or PNG.
// Decoded once, flattened onto the tile background as opaque RGB565 in PSRAM, kept for the session.

// Returns the decoded image, or nullptr if it hasn't arrived yet.
const lv_image_dsc_t* images_get(const char* key);

// Returns true the first time it's called for a key (caller should request it).
bool images_should_request(const char* key);

// Decodes and stores a base64 32-bit BMP or 8-bit PNG. Returns false if it can't.
bool images_store_base64(const char* key, const char* b64);

// Forgets which images were requested but never arrived (call on a new layout).
void images_reset_requests();

// The background icons are flattened onto: a vertical gradient (0xRRGGBB) of `height` rows,
// with the icon's top row at y0. Call before images arrive.
void images_set_backdrop(uint32_t top_rgb, uint32_t bottom_rgb, int y0, int height);
