#include "images.h"

#include <esp_heap_caps.h>
#include <Arduino.h>
#include <lvgl.h>
#include <mbedtls/base64.h>
#include <string.h>

#include <map>
#include <set>
#include <string>

// From LVGL's bundled lodepng (LV_USE_LODEPNG). Its header can't be included from
// C++ (it pulls C++ headers inside extern "C"), so declare the one call we need.
extern "C" unsigned lodepng_decode32(unsigned char** out, unsigned* w, unsigned* h,
                                     const unsigned char* in, size_t insize);

namespace {
std::map<std::string, lv_image_dsc_t*> g_images;
std::set<std::string> g_requested;

uint32_t rd32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24; }

uint8_t channel(uint32_t v, uint32_t mask) {
  if (!mask) return 0xFF;
  return uint8_t((v & mask) >> __builtin_ctz(mask));
}

// Icons are flattened onto the tile background as opaque RGB565, so redraws only copy
// them. (Blending big ARGB images from PSRAM on every redraw starves the panel refill.)
struct Backdrop {
  uint32_t top = 0, bottom = 0;  // vertical gradient, 0xRRGGBB
  int y0 = 0;                    // image's first row within the gradient
  int h = 1;                     // gradient height
} g_backdrop;

uint8_t lerp8(uint32_t a, uint32_t b, int shift, int t) {  // t in 0..255
  const int ca = (a >> shift) & 0xFF, cb = (b >> shift) & 0xFF;
  return uint8_t(ca + (cb - ca) * t / 255);
}

// bgra: rows of B,G,R,A (straight alpha). Returns an opaque RGB565 image in PSRAM.
lv_image_dsc_t* flatten(const uint8_t* bgra, unsigned w, unsigned h, unsigned stride) {
  auto* out = static_cast<uint16_t*>(heap_caps_malloc(size_t(w) * h * 2, MALLOC_CAP_SPIRAM));
  if (!out) return nullptr;
  for (unsigned y = 0; y < h; y++) {
    int t = ((g_backdrop.y0 + int(y)) * 2 + 1) * 255 / (2 * g_backdrop.h);
    t = t < 0 ? 0 : t > 255 ? 255 : t;
    const int br = lerp8(g_backdrop.top, g_backdrop.bottom, 16, t);
    const int bg = lerp8(g_backdrop.top, g_backdrop.bottom, 8, t);
    const int bb = lerp8(g_backdrop.top, g_backdrop.bottom, 0, t);
    const uint8_t* src = bgra + size_t(y) * stride;
    uint16_t* dst = out + size_t(y) * w;
    for (unsigned x = 0; x < w; x++) {
      const int a = src[x * 4 + 3];
      const int r = (src[x * 4 + 2] * a + br * (255 - a) + 127) / 255;
      const int g = (src[x * 4 + 1] * a + bg * (255 - a) + 127) / 255;
      const int b = (src[x * 4 + 0] * a + bb * (255 - a) + 127) / 255;
      dst[x] = uint16_t((r & 0xF8) << 8 | (g & 0xFC) << 3 | b >> 3);
    }
  }
  auto* dsc = new lv_image_dsc_t();
  dsc->header.magic = LV_IMAGE_HEADER_MAGIC;
  dsc->header.cf = LV_COLOR_FORMAT_RGB565;
  dsc->header.w = w;
  dsc->header.h = h;
  dsc->header.stride = w * 2;
  dsc->data_size = w * h * 2;
  dsc->data = reinterpret_cast<const uint8_t*>(out);
  return dsc;
}

// Uncompressed 32-bit BMP (what macOS exports, 8 bits per channel with alpha).
lv_image_dsc_t* decode_bmp(const uint8_t* b, size_t len) {
  if (len < 70) return nullptr;
  const uint32_t off = rd32(b + 10);
  const int32_t w = int32_t(rd32(b + 18));
  int32_t h = int32_t(rd32(b + 22));
  const uint16_t bpp = b[28] | b[29] << 8;
  const uint32_t comp = rd32(b + 30);
  const bool top_down = h < 0;
  if (top_down) h = -h;
  if (bpp != 32 || w <= 0 || h <= 0 || w > 256 || h > 256) return nullptr;
  if (off + size_t(w) * h * 4 > len) return nullptr;

  uint32_t rm = 0x00FF0000, gm = 0x0000FF00, bm = 0x000000FF, am = 0xFF000000;
  if (comp == 3) {  // BI_BITFIELDS: masks follow the 40-byte header fields
    rm = rd32(b + 54);
    gm = rd32(b + 58);
    bm = rd32(b + 62);
    am = rd32(b + 66);
  } else if (comp != 0) {
    return nullptr;
  }

  auto* out = static_cast<uint8_t*>(heap_caps_malloc(size_t(w) * h * 4, MALLOC_CAP_SPIRAM));
  if (!out) return nullptr;
  for (int32_t y = 0; y < h; y++) {
    const uint8_t* src = b + off + size_t(top_down ? y : h - 1 - y) * w * 4;
    uint8_t* dst = out + size_t(y) * w * 4;
    for (int32_t x = 0; x < w; x++) {
      const uint32_t v = rd32(src + x * 4);
      dst[x * 4 + 0] = channel(v, bm);
      dst[x * 4 + 1] = channel(v, gm);
      dst[x * 4 + 2] = channel(v, rm);
      dst[x * 4 + 3] = channel(v, am);
    }
  }
  lv_image_dsc_t* dsc = flatten(out, w, h, w * 4);
  heap_caps_free(out);
  return dsc;
}

// 8-bit PNG via LVGL's lodepng, which returns an lv_draw_buf_t* holding RGBA rows.
lv_image_dsc_t* decode_png(const uint8_t* png, size_t len) {
  unsigned char* out = nullptr;
  unsigned w = 0, h = 0;
  const unsigned err = lodepng_decode32(&out, &w, &h, png, len);
  if (err || !out) {
    Serial.printf("png error %u\n", err);
    return nullptr;
  }
  auto* buf = reinterpret_cast<lv_draw_buf_t*>(out);
  for (unsigned y = 0; y < h; y++) {  // R,G,B,A -> B,G,R,A
    uint8_t* row = buf->data + y * buf->header.stride;
    for (unsigned x = 0; x < w; x++) {
      uint8_t* q = row + x * 4;
      const uint8_t r = q[0];
      q[0] = q[2];
      q[2] = r;
    }
  }
  lv_image_dsc_t* dsc = flatten(buf->data, w, h, buf->header.stride);
  lv_draw_buf_destroy(buf);
  return dsc;
}

}  // namespace

const lv_image_dsc_t* images_get(const char* key) {
  auto it = g_images.find(key);
  return it == g_images.end() ? nullptr : it->second;
}

bool images_should_request(const char* key) {
  if (g_images.count(key)) return false;
  return g_requested.insert(key).second;
}

bool images_store_base64(const char* key, const char* b64) {
  if (g_images.count(key)) return true;  // already have it; tiles may point at it
  const size_t b64_len = strlen(b64);
  size_t png_len = 0;
  auto* png = static_cast<uint8_t*>(heap_caps_malloc(b64_len, MALLOC_CAP_SPIRAM));
  if (!png) {
    Serial.printf("image %s: no memory for %u bytes\n", key, (unsigned)b64_len);
    return false;
  }
  const int b64_err = mbedtls_base64_decode(png, b64_len, &png_len,
                                            reinterpret_cast<const uint8_t*>(b64), b64_len);
  if (b64_err != 0) {
    Serial.printf("image %s: base64 error %d (len %u)\n", key, b64_err, (unsigned)b64_len);
    heap_caps_free(png);
    return false;
  }

  lv_image_dsc_t* dsc = (png_len > 2 && png[0] == 'B' && png[1] == 'M')
                            ? decode_bmp(png, png_len)
                            : decode_png(png, png_len);
  heap_caps_free(png);
  if (!dsc) {
    Serial.printf("image %s: unsupported or corrupt image (%u bytes)\n", key, (unsigned)png_len);
    return false;
  }
  g_images[key] = dsc;
  return true;
}

void images_reset_requests() { g_requested.clear(); }

void images_set_backdrop(uint32_t top_rgb, uint32_t bottom_rgb, int y0, int height) {
  g_backdrop.top = top_rgb;
  g_backdrop.bottom = bottom_rgb;
  g_backdrop.y0 = y0;
  g_backdrop.h = height > 0 ? height : 1;
}
