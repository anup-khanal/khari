// Khari UI.
// Header: page title + date on the left, clock + connection on the right.
// Tiles: app tiles show the real macOS app icon on dark glass (MiraBox style);
// action tiles are colored with a glass icon chip; toggles are dark when off and
// fill with color when on. Pages switch instantly on a swipe (no scroll animation,
// which the ESP32-S3 can't render smoothly at 800x480).
#include "ui.h"

#include <esp32_smartdisplay.h>
#include <lvgl.h>
#include <time.h>

#include <string>
#include <vector>

#include "icons.h"
#include "images.h"

namespace {

// Layout (800 x 480)
constexpr int kHeaderH = 84;
constexpr int kDotsH = 30;
constexpr int kCols = 5;
constexpr int kRows = 3;
constexpr int kGap = 12;
constexpr int kTileW = 140;
constexpr int kTileH = 112;
constexpr int kRadius = 24;
constexpr int kChip = 46;

// Palette (iOS dark mode)
// The screen background is one flat, neutral color. A dark gradient looked like faint
// lines on this panel: in 16-bit color its few steps change red, green and blue at
// different rows, so they show as tinted bands. 0x101010 is exactly gray in 16-bit color.
const lv_color_t kBg = lv_color_hex(0x101010);
const lv_color_t kGlassTop = lv_color_hex(0x26272C);
const lv_color_t kGlassBottom = lv_color_hex(0x18181B);
const lv_color_t kGlassPressedTop = lv_color_hex(0x33343A);
const lv_color_t kGlassPressedBottom = lv_color_hex(0x232327);
const lv_color_t kChipOff = lv_color_hex(0x3A3A3C);
const lv_color_t kTextPrimary = lv_color_hex(0xFFFFFF);
const lv_color_t kTextSecondary = lv_color_hex(0x8E8E93);
const lv_color_t kDotOff = lv_color_hex(0x3A3A3C);
const lv_color_t kGreen = lv_color_hex(0x30D158);
const lv_color_t kOrange = lv_color_hex(0xFF9F0A);
const lv_color_t kDefaultTile = lv_color_hex(0x0A84FF);

enum class Kind { App, Action, Toggle, Widget };

struct Tile {
  std::string id;
  Kind kind = Kind::Action;
  lv_obj_t* obj = nullptr;
  lv_obj_t* chip = nullptr;    // glyph chip (action/toggle, or app fallback)
  lv_obj_t* glyph = nullptr;
  lv_obj_t* image = nullptr;   // app icon
  lv_obj_t* sub = nullptr;
  std::string image_key;
  const char* glyph_off = nullptr;
  const char* glyph_on = nullptr;
  std::string sub_off, sub_on;
  lv_color_t color;
  bool active = false;
  // Widgets: a live tile, 1 or 2 buttons wide, whose text the Mac updates.
  int span = 1;
  lv_obj_t* w_title = nullptr;
  lv_obj_t* w_value = nullptr;
  lv_obj_t* w_detail = nullptr;
  lv_obj_t* w_bar = nullptr;
  lv_obj_t* w_art = nullptr;   // optional picture on the left (album art)
  lv_obj_t* w_lines[3] = {};   // list mode (e.g. today's meetings), instead of value/detail/bar
  bool list_mode = false;
  std::string art_key;
};

PressHandler g_on_press = nullptr;
ImageRequestHandler g_on_image_request = nullptr;

lv_obj_t* g_title = nullptr;
lv_obj_t* g_date = nullptr;
lv_obj_t* g_logo = nullptr;     // optional logo, top left of the header
std::string g_logo_key;
lv_obj_t* g_clock = nullptr;
lv_obj_t* g_wx_icon = nullptr;
lv_obj_t* g_wx_temp = nullptr;
lv_obj_t* g_wx_sep = nullptr;
lv_obj_t* g_wx_detail = nullptr;
lv_obj_t* g_status_dot = nullptr;
lv_obj_t* g_status_label = nullptr;
lv_obj_t* g_body = nullptr;
lv_obj_t* g_pages_box = nullptr;
lv_obj_t* g_dots = nullptr;
lv_obj_t* g_wait_icon = nullptr;
lv_obj_t* g_wait_detail = nullptr;
lv_obj_t* g_toast = nullptr;
lv_obj_t* g_toast_label = nullptr;
lv_timer_t* g_toast_timer = nullptr;

std::vector<Tile*> g_tiles;
std::vector<lv_obj_t*> g_pages;
std::vector<std::string> g_page_names;
int g_page = 0;
uint32_t g_last_gesture = 0;
lv_point_t g_press_point = {0, 0};  // where the current touch started
constexpr int kTapSlop = 20;         // a touch that moves further than this is a swipe, not a tap

std::string g_status_text = "Starting";
bool g_connected = false;

// Clock: UTC epoch at a millis() reference, plus the local offset
int64_t g_epoch = 0;
uint32_t g_epoch_ms = 0;
int32_t g_offset = 0;
bool g_h24 = false;
int g_last_minute = -1;

lv_style_transition_dsc_t g_press_transition;
const lv_style_prop_t kPressProps[] = {LV_STYLE_TRANSFORM_WIDTH, LV_STYLE_TRANSFORM_HEIGHT,
                                       LV_STYLE_BG_COLOR, LV_STYLE_BG_GRAD_COLOR,
                                       LV_STYLE_PROP_INV};

const char* glyph(const char* name) {
  if (name && *name) {
    for (const auto& g : kIconGlyphs) {
      if (strcmp(g.name, name) == 0) return g.utf8;
    }
  }
  return nullptr;
}

lv_color_t parse_color(const char* hex, lv_color_t fallback) {
  if (!hex || hex[0] != '#' || strlen(hex) != 7) return fallback;
  return lv_color_hex(strtoul(hex + 1, nullptr, 16));
}

lv_obj_t* make_label(lv_obj_t* parent, const lv_font_t* font, lv_color_t color, const char* text) {
  lv_obj_t* l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, color, 0);
  lv_label_set_text(l, text);
  return l;
}

lv_obj_t* make_box(lv_obj_t* parent) {
  lv_obj_t* o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  return o;
}

void set_gradient(lv_obj_t* o, lv_color_t top, lv_color_t bottom, lv_style_selector_t sel) {
  lv_obj_set_style_bg_color(o, top, sel);
  lv_obj_set_style_bg_grad_color(o, bottom, sel);
}

// ---------------------------------------------------------------------------
// Header: clock and status

void render_clock() {
  if (!g_epoch) return;
  const int64_t now = g_epoch + (millis() - g_epoch_ms) / 1000 + g_offset;
  time_t t = static_cast<time_t>(now);
  struct tm tm;
  gmtime_r(&t, &tm);
  if (tm.tm_min == g_last_minute) return;
  g_last_minute = tm.tm_min;

  char buf[40];
  if (g_h24) {
    strftime(buf, sizeof buf, "%H:%M", &tm);
  } else {
    int h = tm.tm_hour % 12;
    snprintf(buf, sizeof buf, "%d:%02d %s", h ? h : 12, tm.tm_min, tm.tm_hour < 12 ? "AM" : "PM");
  }
  lv_label_set_text(g_clock, buf);
  strftime(buf, sizeof buf, "%A, %B %e", &tm);
  lv_label_set_text(g_date, buf);
}

void clock_tick(lv_timer_t*) { render_clock(); }

void render_status() {
  lv_label_set_text(g_status_label, g_status_text.c_str());
  lv_obj_set_style_bg_color(g_status_dot, g_connected ? kGreen : kOrange, 0);
  if (g_wait_detail) lv_label_set_text(g_wait_detail, g_status_text.c_str());
  if (g_wait_icon) {
    const bool wifi = g_status_text.find("Wi-Fi") != std::string::npos;
    lv_label_set_text(g_wait_icon, glyph(wifi ? "wifi_off" : "link_off"));
  }
}

// ---------------------------------------------------------------------------
// Toast

void toast_anim_y(void* obj, int32_t v) { lv_obj_set_y(static_cast<lv_obj_t*>(obj), v); }

void toast_slide(int32_t to) {
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, g_toast);
  lv_anim_set_exec_cb(&a, toast_anim_y);
  lv_anim_set_values(&a, lv_obj_get_y(g_toast), to);
  lv_anim_set_duration(&a, 240);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
  lv_anim_start(&a);
}

void toast_hide(lv_timer_t*) {
  g_toast_timer = nullptr;
  toast_slide(-80);
}

void build_toast() {
  g_toast = make_box(lv_layer_top());
  lv_obj_set_size(g_toast, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_style_bg_color(g_toast, lv_color_hex(0x2C2C2E), 0);
  lv_obj_set_style_bg_opa(g_toast, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(g_toast, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_pad_hor(g_toast, 22, 0);
  lv_obj_set_style_pad_ver(g_toast, 12, 0);
  lv_obj_set_style_border_width(g_toast, 1, 0);
  lv_obj_set_style_border_color(g_toast, lv_color_hex(0x48484A), 0);
  lv_obj_align(g_toast, LV_ALIGN_TOP_MID, 0, -80);
  g_toast_label = make_label(g_toast, &inter_medium_15, kTextPrimary, "");
}

// ---------------------------------------------------------------------------
// Tiles

void apply_tile_look(Tile* t) {
  lv_obj_t* o = t->obj;
  const bool filled = t->kind == Kind::Action || (t->kind == Kind::Toggle && t->active);
  if (filled) {
    set_gradient(o, lv_color_lighten(t->color, LV_OPA_20), t->color, 0);
    set_gradient(o, t->color, lv_color_darken(t->color, LV_OPA_20), LV_STATE_PRESSED);
    lv_obj_set_style_border_color(o, lv_color_white(), 0);
    lv_obj_set_style_border_opa(o, LV_OPA_30, 0);
  } else {
    set_gradient(o, kGlassTop, kGlassBottom, 0);
    // App icons are pre-blended onto the normal glass colors, so app tiles keep them when pressed.
    if (t->kind == Kind::App) set_gradient(o, kGlassTop, kGlassBottom, LV_STATE_PRESSED);
    else set_gradient(o, kGlassPressedTop, kGlassPressedBottom, LV_STATE_PRESSED);
    lv_obj_set_style_border_color(o, lv_color_white(), 0);
    lv_obj_set_style_border_opa(o, LV_OPA_10, 0);
  }

  if (t->chip) {
    if (filled) {
      lv_obj_set_style_bg_color(t->chip, lv_color_white(), 0);
      lv_obj_set_style_bg_opa(t->chip, LV_OPA_20, 0);
    } else {
      lv_obj_set_style_bg_color(t->chip, t->kind == Kind::Toggle ? t->color : kChipOff, 0);
      lv_obj_set_style_bg_opa(t->chip, LV_OPA_COVER, 0);
    }
    const bool on = t->kind == Kind::Toggle && t->active;
    lv_label_set_text(t->glyph, on && t->glyph_on ? t->glyph_on : t->glyph_off);
  }

  if (t->sub) {
    const std::string& s = (t->kind == Kind::Toggle && t->active) ? t->sub_on : t->sub_off;
    lv_label_set_text(t->sub, s.c_str());
    lv_obj_set_style_text_color(t->sub, filled ? lv_color_white() : kTextSecondary, 0);
    lv_obj_set_style_text_opa(t->sub, filled ? LV_OPA_80 : LV_OPA_COVER, 0);
  }
}

void show_image(Tile* t, const lv_image_dsc_t* dsc) {
  if (!t->image) {
    t->image = lv_image_create(t->obj);
    lv_obj_remove_flag(t->image, LV_OBJ_FLAG_CLICKABLE);
  }
  lv_image_set_src(t->image, dsc);
  lv_obj_align(t->image, LV_ALIGN_TOP_MID, 0, 6);
  if (t->chip) lv_obj_add_flag(t->chip, LV_OBJ_FLAG_HIDDEN);
}

void on_tile_pressed(lv_event_t*) { lv_indev_get_point(lv_indev_active(), &g_press_point); }

// True if the finger moved far enough since the press for this to be a swipe.
bool touch_moved() {
  lv_point_t p;
  lv_indev_get_point(lv_indev_active(), &p);
  return LV_ABS(p.x - g_press_point.x) > kTapSlop || LV_ABS(p.y - g_press_point.y) > kTapSlop;
}

void on_tile_clicked(lv_event_t* e) {
  if (touch_moved() || lv_tick_elaps(g_last_gesture) < 400) return;  // this touch was a swipe
  auto* t = static_cast<Tile*>(lv_event_get_user_data(e));
  if (t->kind == Kind::Toggle) {  // flip right away; the Mac confirms with a state message
    t->active = !t->active;
    apply_tile_look(t);
  }
  if (g_on_press) g_on_press(t->id.c_str());
}

int tile_width(int span) { return span * kTileW + (span - 1) * kGap; }

// Text column of a widget: right of the art when there is some.
int widget_text_x(Tile* t) { return t->w_art && !lv_obj_has_flag(t->w_art, LV_OBJ_FLAG_HIDDEN) ? 112 : 14; }

void layout_widget(Tile* t) {
  const int x = widget_text_x(t);
  const int w = tile_width(t->span) - x - 14;
  lv_obj_set_pos(t->glyph, x - 2, 8);
  lv_obj_set_pos(t->w_title, x + 30, 14);
  lv_obj_set_width(t->w_title, w - 30);
  lv_obj_set_pos(t->w_value, x, 42);
  lv_obj_set_width(t->w_value, w);
  lv_obj_set_pos(t->w_detail, x, 78);
  lv_obj_set_width(t->w_detail, w);
  lv_obj_set_pos(t->w_bar, x, 100);
  lv_obj_set_width(t->w_bar, w);
  for (int i = 0; i < 3; i++) {
    lv_obj_set_pos(t->w_lines[i], x, 40 + i * 22);
    lv_obj_set_width(t->w_lines[i], w);
  }
}

// List mode shows up to 3 lines of text in place of the value, detail and bar.
void set_widget_list(Tile* t, const char* text) {
  t->list_mode = *text != 0;
  for (lv_obj_t* o : {t->w_value, t->w_detail}) {
    if (t->list_mode) lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
  }
  if (t->list_mode) lv_obj_add_flag(t->w_bar, LV_OBJ_FLAG_HIDDEN);
  const char* p = text;
  for (int i = 0; i < 3; i++) {
    const char* nl = strchr(p, '\n');
    const size_t n = nl ? nl - p : strlen(p);
    std::string line(p, n);
    lv_label_set_text(t->w_lines[i], line.c_str());
    if (t->list_mode && n) lv_obj_remove_flag(t->w_lines[i], LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(t->w_lines[i], LV_OBJ_FLAG_HIDDEN);
    p = nl ? nl + 1 : p + n;
  }
}

// Width of UTF-8 `text` in `font`, from each letter's advance.
int text_width(const char* text, const lv_font_t* font) {
  int width = 0;
  const auto* p = reinterpret_cast<const uint8_t*>(text);
  while (*p) {
    uint32_t c = *p++;
    int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    if (extra) c &= 0x3F >> extra;
    while (extra-- && (*p & 0xC0) == 0x80) c = (c << 6) | (*p++ & 0x3F);
    width += lv_font_get_glyph_width(font, c, 0);
  }
  return width;
}

// Big text when it fits, smaller when it doesn't.
void set_widget_value(Tile* t, const char* text) {
  const int w = tile_width(t->span) - widget_text_x(t) - 14;
  const lv_font_t* font = text_width(text, &inter_semibold_28) <= w ? &inter_semibold_28 : &inter_semibold_17;
  lv_obj_set_style_text_font(t->w_value, font, 0);
  lv_obj_set_y(t->w_value, font == &inter_semibold_28 ? 40 : 48);
  lv_label_set_text(t->w_value, text);
}

void show_art(Tile* t, const lv_image_dsc_t* dsc) {
  lv_image_set_src(t->w_art, dsc);
  lv_obj_remove_flag(t->w_art, LV_OBJ_FLAG_HIDDEN);
  layout_widget(t);
  set_widget_value(t, lv_label_get_text(t->w_value));
}

void set_widget_art(Tile* t, const char* key) {
  if (t->art_key == key) return;
  t->art_key = key;
  if (!*key) {
    lv_obj_add_flag(t->w_art, LV_OBJ_FLAG_HIDDEN);
    layout_widget(t);
    set_widget_value(t, lv_label_get_text(t->w_value));
    return;
  }
  if (const lv_image_dsc_t* dsc = images_get(key)) show_art(t, dsc);
  else if (images_should_request(key) && g_on_image_request) g_on_image_request(key);
}

void make_widget(Tile* t, JsonObjectConst b) {
  lv_obj_t* o = t->obj;
  t->w_art = lv_image_create(o);
  lv_obj_remove_flag(t->w_art, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_pos(t->w_art, 12, 12);
  lv_obj_add_flag(t->w_art, LV_OBJ_FLAG_HIDDEN);

  t->glyph = make_label(o, &icons_28, t->color, t->glyph_off);
  t->w_title = make_label(o, &inter_medium_13, kTextSecondary, b["label"] | "");
  lv_label_set_long_mode(t->w_title, LV_LABEL_LONG_MODE_DOTS);
  t->w_value = make_label(o, &inter_semibold_28, kTextPrimary, "");
  lv_label_set_long_mode(t->w_value, LV_LABEL_LONG_MODE_DOTS);
  t->w_detail = make_label(o, &inter_medium_13, kTextSecondary, "");
  lv_label_set_long_mode(t->w_detail, LV_LABEL_LONG_MODE_DOTS);

  t->w_bar = make_box(o);
  lv_obj_set_height(t->w_bar, 4);
  lv_obj_set_style_radius(t->w_bar, 2, 0);
  lv_obj_set_style_bg_color(t->w_bar, kChipOff, 0);
  lv_obj_set_style_bg_opa(t->w_bar, LV_OPA_COVER, 0);
  lv_obj_t* fill = make_box(t->w_bar);
  lv_obj_set_height(fill, 4);
  lv_obj_set_style_radius(fill, 2, 0);
  lv_obj_set_style_bg_color(fill, t->color, 0);
  lv_obj_set_style_bg_opa(fill, LV_OPA_COVER, 0);
  lv_obj_add_flag(t->w_bar, LV_OBJ_FLAG_HIDDEN);

  for (int i = 0; i < 3; i++) {
    t->w_lines[i] = make_label(o, &inter_medium_15, kTextPrimary, "");
    lv_label_set_long_mode(t->w_lines[i], LV_LABEL_LONG_MODE_DOTS);
    lv_obj_add_flag(t->w_lines[i], LV_OBJ_FLAG_HIDDEN);
  }

  layout_widget(t);
  set_widget_value(t, "-");
}

void update_widget(Tile* t, JsonObjectConst d) {
  if (d["title"].is<const char*>()) lv_label_set_text(t->w_title, d["title"]);
  if (d["icon"].is<const char*>()) {
    if (const char* g = glyph(d["icon"])) lv_label_set_text(t->glyph, g);
  }
  if (d["image"].is<const char*>()) set_widget_art(t, d["image"]);
  if (d["value"].is<const char*>()) set_widget_value(t, d["value"]);
  if (d["detail"].is<const char*>()) lv_label_set_text(t->w_detail, d["detail"]);
  if (d["list"].is<const char*>()) set_widget_list(t, d["list"]);
  if (!d["progress"].isNull() && !t->list_mode) {
    const int pct = d["progress"] | -1;
    if (pct < 0) {
      lv_obj_add_flag(t->w_bar, LV_OBJ_FLAG_HIDDEN);
    } else {
      lv_obj_remove_flag(t->w_bar, LV_OBJ_FLAG_HIDDEN);
      const int w = lv_obj_get_style_width(t->w_bar, LV_PART_MAIN);
      lv_obj_set_width(lv_obj_get_child(t->w_bar, 0), LV_MAX(4, w * LV_MIN(pct, 100) / 100));
    }
  }
}

void make_tile(lv_obj_t* parent, JsonObjectConst b) {
  auto* t = new Tile();
  t->id = b["id"] | "";
  t->color = parse_color(b["color"] | (const char*)nullptr, kDefaultTile);
  t->image_key = b["image"] | "";
  t->kind = (b["widget"] | false) ? Kind::Widget
            : (b["toggle"] | false) ? Kind::Toggle : !t->image_key.empty() ? Kind::App : Kind::Action;
  t->span = t->kind == Kind::Widget ? LV_CLAMP(1, b["span"] | 1, 3) : 1;
  if (t->kind == Kind::Widget) t->image_key.clear();
  t->glyph_off = glyph(b["icon"] | (const char*)nullptr);
  if (!t->glyph_off) t->glyph_off = glyph(t->kind == Kind::App ? "apps" : "star");
  t->glyph_on = glyph(b["icon_active"] | (const char*)nullptr);
  t->sub_off = b["sub"] | "";
  t->sub_on = b["sub_active"] | t->sub_off.c_str();

  lv_obj_t* o = make_box(parent);
  lv_obj_set_size(o, tile_width(t->span), kTileH);
  lv_obj_set_style_radius(o, kRadius, 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_grad_dir(o, LV_GRAD_DIR_VER, 0);
  lv_obj_set_style_border_width(o, 1, 0);
  lv_obj_set_style_border_side(o, LV_BORDER_SIDE_TOP, 0);  // thin highlight on the top edge
  lv_obj_set_style_transform_width(o, -5, LV_STATE_PRESSED);
  lv_obj_set_style_transform_height(o, -5, LV_STATE_PRESSED);
  lv_obj_set_style_transition(o, &g_press_transition, 0);
  lv_obj_set_style_transition(o, &g_press_transition, LV_STATE_PRESSED);
  lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
  t->obj = o;

  const char* label_text = b["label"] | t->id.c_str();
  if (t->kind == Kind::Widget) {
    make_widget(t, b);
  } else if (t->kind == Kind::App) {
    // Big app icon on top, centered label below (fallback chip until the icon arrives)
    t->chip = make_box(o);
    lv_obj_set_size(t->chip, 60, 60);
    lv_obj_set_style_radius(t->chip, 15, 0);
    lv_obj_align(t->chip, LV_ALIGN_TOP_MID, 0, 10);
    t->glyph = make_label(t->chip, &icons_28, kTextPrimary, "");
    lv_obj_center(t->glyph);

    lv_obj_t* label = make_label(o, &inter_semibold_17, kTextPrimary, label_text);
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(label, kTileW - 20);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(label, LV_ALIGN_BOTTOM_MID, 0, -11);
  } else {
    // Glass chip top-left, label and subtitle bottom-left
    t->chip = make_box(o);
    lv_obj_set_size(t->chip, kChip, kChip);
    lv_obj_set_style_radius(t->chip, LV_RADIUS_CIRCLE, 0);
    lv_obj_align(t->chip, LV_ALIGN_TOP_LEFT, 12, 12);
    t->glyph = make_label(t->chip, &icons_28, kTextPrimary, "");
    lv_obj_center(t->glyph);

    const bool has_sub = !t->sub_off.empty() || !t->sub_on.empty();
    lv_obj_t* label = make_label(o, &inter_semibold_17, kTextPrimary, label_text);
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(label, kTileW - 26);
    lv_obj_align(label, LV_ALIGN_BOTTOM_LEFT, 14, has_sub ? -29 : -13);
    if (has_sub) {
      t->sub = make_label(o, &inter_medium_13, kTextSecondary, "");
      lv_label_set_long_mode(t->sub, LV_LABEL_LONG_MODE_DOTS);
      lv_obj_set_width(t->sub, kTileW - 26);
      lv_obj_align(t->sub, LV_ALIGN_BOTTOM_LEFT, 14, -12);
    }
  }

  apply_tile_look(t);

  if (!t->image_key.empty()) {
    if (const lv_image_dsc_t* dsc = images_get(t->image_key.c_str())) {
      show_image(t, dsc);
    } else if (images_should_request(t->image_key.c_str()) && g_on_image_request) {
      g_on_image_request(t->image_key.c_str());
    }
  }

  lv_obj_add_event_cb(o, on_tile_pressed, LV_EVENT_PRESSED, t);
  lv_obj_add_event_cb(o, on_tile_clicked, LV_EVENT_CLICKED, t);
  g_tiles.push_back(t);
}

// ---------------------------------------------------------------------------
// Pages

void show_page(int index) {
  if (g_pages.empty()) return;
  index = LV_CLAMP(0, index, (int)g_pages.size() - 1);
  g_page = index;
  for (size_t i = 0; i < g_pages.size(); i++) {
    const bool on = (int)i == index;
    if (on)
      lv_obj_remove_flag(g_pages[i], LV_OBJ_FLAG_HIDDEN);
    else
      lv_obj_add_flag(g_pages[i], LV_OBJ_FLAG_HIDDEN);
    lv_obj_t* dot = lv_obj_get_child(g_dots, i);
    lv_obj_set_width(dot, on ? 22 : 8);
    lv_obj_set_style_bg_color(dot, on ? kTextPrimary : kDotOff, 0);
  }
  lv_label_set_text(g_title, g_page_names[index].c_str());
}

void on_gesture(lv_event_t*) {
  const lv_dir_t dir = lv_indev_get_gesture_dir(lv_indev_active());
  g_last_gesture = lv_tick_get();  // any swipe, even past the first/last page
  if (dir == LV_DIR_LEFT && g_page < (int)g_pages.size() - 1) {
    g_last_gesture = lv_tick_get();
    show_page(g_page + 1);
  } else if (dir == LV_DIR_RIGHT && g_page > 0) {
    g_last_gesture = lv_tick_get();
    show_page(g_page - 1);
  }
}

void on_dot_clicked(lv_event_t* e) {
  show_page((int)(intptr_t)lv_event_get_user_data(e));
}

void clear_body() {
  lv_obj_clean(g_body);
  g_pages_box = g_dots = g_wait_icon = g_wait_detail = nullptr;
  for (auto* t : g_tiles) delete t;
  g_tiles.clear();
  g_pages.clear();
  g_page_names.clear();
}

void show_waiting() {
  clear_body();
  lv_label_set_text(g_title, "Khari");

  lv_obj_t* col = make_box(g_body);
  lv_obj_set_size(col, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(col, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(col, 10, 0);
  lv_obj_align(col, LV_ALIGN_CENTER, 0, -24);

  g_wait_icon = make_label(col, &icons_72, kTextSecondary, glyph("link_off"));
  lv_obj_set_style_pad_bottom(g_wait_icon, 8, 0);
  make_label(col, &inter_semibold_28, kTextPrimary, "Connecting to your Mac");
  g_wait_detail = make_label(col, &inter_medium_15, kTextSecondary, "");
  render_status();
}

}  // namespace

// ---------------------------------------------------------------------------

void ui_init(PressHandler on_press, ImageRequestHandler on_image_request) {
  g_on_press = on_press;
  g_on_image_request = on_image_request;

  lv_style_transition_dsc_init(&g_press_transition, kPressProps, lv_anim_path_ease_out, 110, 0,
                               nullptr);

  // Icon sits at y = 6 in the tile's content area (1 px top border) -> row 7 of the gradient.
  images_set_backdrop(lv_color_to_u32(kGlassTop) & 0xFFFFFF, lv_color_to_u32(kGlassBottom) & 0xFFFFFF, 7, kTileH);

  lv_obj_t* scr = lv_screen_active();
  lv_obj_set_style_bg_color(scr, kBg, 0);
  lv_obj_set_style_bg_grad_dir(scr, LV_GRAD_DIR_NONE, 0);
  lv_obj_set_style_text_font(scr, &inter_medium_15, 0);
  lv_obj_set_style_text_color(scr, kTextPrimary, 0);
  lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

  // Header
  lv_obj_t* header = make_box(scr);
  lv_obj_set_size(header, LV_PCT(100), kHeaderH);
  lv_obj_set_style_pad_hor(header, 26, 0);

  g_logo = lv_image_create(header);
  lv_obj_remove_flag(g_logo, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_align(g_logo, LV_ALIGN_TOP_LEFT, 0, 14);
  lv_obj_add_flag(g_logo, LV_OBJ_FLAG_HIDDEN);

  g_title = make_label(header, &inter_semibold_28, kTextPrimary, "Khari");
  lv_obj_align(g_title, LV_ALIGN_TOP_LEFT, 0, 14);
  g_date = make_label(header, &inter_medium_15, kTextSecondary, "");
  lv_obj_align(g_date, LV_ALIGN_TOP_LEFT, 1, 50);

  // Top right: [weather icon] [temp] | [clock]
  lv_obj_t* top = make_box(header);
  lv_obj_set_size(top, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(top, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(top, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(top, 8, 0);
  lv_obj_align(top, LV_ALIGN_TOP_RIGHT, 0, 14);
  g_wx_icon = make_label(top, &icons_28, kTextSecondary, "");
  g_wx_temp = make_label(top, &inter_semibold_28, kTextPrimary, "");
  g_wx_sep = make_box(top);
  lv_obj_set_size(g_wx_sep, 1, 24);
  lv_obj_set_style_bg_color(g_wx_sep, lv_color_white(), 0);
  lv_obj_set_style_bg_opa(g_wx_sep, LV_OPA_20, 0);
  lv_obj_set_style_margin_hor(g_wx_sep, 6, 0);
  for (lv_obj_t* o : {g_wx_icon, g_wx_temp, g_wx_sep}) lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
  g_clock = make_label(top, &inter_semibold_28, kTextPrimary, "");

  lv_obj_t* status = make_box(header);
  lv_obj_set_size(status, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(status, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(status, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(status, 7, 0);
  lv_obj_align(status, LV_ALIGN_TOP_RIGHT, 0, 52);
  g_wx_detail = make_label(status, &inter_medium_13, kTextSecondary, "");
  lv_obj_set_style_margin_right(g_wx_detail, 10, 0);
  lv_obj_add_flag(g_wx_detail, LV_OBJ_FLAG_HIDDEN);
  g_status_dot = make_box(status);
  lv_obj_set_size(g_status_dot, 7, 7);
  lv_obj_set_style_radius(g_status_dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(g_status_dot, LV_OPA_COVER, 0);
  g_status_label = make_label(status, &inter_medium_13, kTextSecondary, "");

  g_body = make_box(scr);
  lv_obj_set_size(g_body, LV_PCT(100), LV_VER_RES - kHeaderH);
  lv_obj_align(g_body, LV_ALIGN_BOTTOM_MID, 0, 0);
  // Swipes bubble up from tiles and pages; stop here so the body receives them.
  lv_obj_remove_flag(g_body, LV_OBJ_FLAG_GESTURE_BUBBLE);
  lv_obj_add_event_cb(g_body, on_gesture, LV_EVENT_GESTURE, nullptr);

  build_toast();
  show_waiting();
  lv_timer_create(clock_tick, 1000, nullptr);
}

void ui_set_status(const char* text, bool connected) {
  g_status_text = text;
  g_connected = connected;
  render_status();
}

void ui_toast(const char* text) {
  if (!g_toast || !text || !*text) return;
  lv_label_set_text(g_toast_label, text);
  if (g_toast_timer) {
    lv_timer_reset(g_toast_timer);
  } else {
    toast_slide(16);
    g_toast_timer = lv_timer_create(toast_hide, 2200, nullptr);
    lv_timer_set_repeat_count(g_toast_timer, 1);
  }
}

// Sleep: the backlight goes off behind a black cover on the top layer. The cover takes
// the touch that wakes the pad, so that tap never presses the button underneath.
static lv_obj_t* g_sleep_cover = nullptr;

static void wake(lv_event_t* e) {
  if (lv_event_get_code(e) == LV_EVENT_PRESSED) {
    smartdisplay_lcd_set_backlight(1.0f);
  } else if (g_sleep_cover) {  // released or press lost: remove the cover once the touch ends
    lv_obj_delete_async(g_sleep_cover);
    g_sleep_cover = nullptr;
  }
}

// Auto-sleep: after this many seconds without a touch (0 = never). LVGL counts the time
// since the last touch; widget and clock updates don't reset it.
static uint32_t g_sleep_after_s = 0;

static void auto_sleep_check(lv_timer_t*) {
  if (g_sleep_after_s && lv_display_get_inactive_time(nullptr) >= g_sleep_after_s * 1000) ui_sleep();
}

void ui_set_sleep_after(uint32_t seconds) {
  static lv_timer_t* timer = nullptr;
  g_sleep_after_s = seconds;
  if (!timer) timer = lv_timer_create(auto_sleep_check, 1000, nullptr);
}

void ui_sleep() {
  if (g_sleep_cover) return;
  g_sleep_cover = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(g_sleep_cover);
  lv_obj_set_size(g_sleep_cover, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_bg_color(g_sleep_cover, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(g_sleep_cover, LV_OPA_COVER, 0);
  lv_obj_add_flag(g_sleep_cover, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(g_sleep_cover, wake, LV_EVENT_PRESSED, nullptr);
  lv_obj_add_event_cb(g_sleep_cover, wake, LV_EVENT_RELEASED, nullptr);
  lv_obj_add_event_cb(g_sleep_cover, wake, LV_EVENT_PRESS_LOST, nullptr);
  smartdisplay_lcd_set_backlight(0.0f);
}

void ui_apply_layout(JsonArrayConst pages) {
  if (pages.size() == 0) {
    show_waiting();
    return;
  }
  const int keep_page = g_page;
  clear_body();
  images_reset_requests();

  const int pad_x = (LV_HOR_RES - kCols * kTileW - (kCols - 1) * kGap) / 2;
  for (JsonObjectConst page : pages) {
    lv_obj_t* p = make_box(g_body);
    lv_obj_set_size(p, LV_PCT(100), LV_VER_RES - kHeaderH - kDotsH);
    lv_obj_set_style_pad_hor(p, pad_x, 0);
    lv_obj_set_style_pad_top(p, 4, 0);
    lv_obj_set_style_pad_row(p, kGap, 0);
    lv_obj_set_style_pad_column(p, kGap, 0);
    lv_obj_set_flex_flow(p, LV_FLEX_FLOW_ROW_WRAP);

    int count = 0;
    for (JsonObjectConst b : page["buttons"].as<JsonArrayConst>()) {
      count += (b["widget"] | false) ? LV_CLAMP(1, b["span"] | 1, 3) : 1;
      if (count > kCols * kRows) break;  // one screen per page
      make_tile(p, b);
    }
    g_pages.push_back(p);
    g_page_names.push_back(page["name"] | "Page");
  }

  // Page dots (tappable)
  g_dots = make_box(g_body);
  lv_obj_set_size(g_dots, LV_SIZE_CONTENT, kDotsH);
  lv_obj_set_flex_flow(g_dots, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(g_dots, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(g_dots, 8, 0);
  lv_obj_align(g_dots, LV_ALIGN_BOTTOM_MID, 0, -2);
  for (size_t i = 0; i < g_pages.size(); i++) {
    lv_obj_t* dot = make_box(g_dots);
    lv_obj_set_size(dot, 8, 8);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    lv_obj_set_ext_click_area(dot, 10);
    lv_obj_add_flag(dot, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(dot, on_dot_clicked, LV_EVENT_CLICKED, (void*)(intptr_t)i);
  }
  if (g_pages.size() < 2) lv_obj_add_flag(g_dots, LV_OBJ_FLAG_HIDDEN);
  show_page(keep_page);
}

void ui_set_active(const char* id, bool active) {
  for (auto* t : g_tiles) {
    if (t->id == id && t->kind == Kind::Toggle && t->active != active) {
      t->active = active;
      apply_tile_look(t);
    }
  }
}

// Shows the logo and moves the title and date right of it (or back when there's none).
static void place_logo(const lv_image_dsc_t* dsc) {
  const int x = dsc ? (int)dsc->header.w + 14 : 0;  // the Mac sends it at most 160 x 56
  if (dsc) {
    lv_image_set_src(g_logo, dsc);
    lv_obj_remove_flag(g_logo, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(g_logo, LV_OBJ_FLAG_HIDDEN);
  }
  lv_obj_align(g_title, LV_ALIGN_TOP_LEFT, x, 14);
  lv_obj_align(g_date, LV_ALIGN_TOP_LEFT, x + 1, 50);
}

void ui_set_logo(const char* key) {
  g_logo_key = key ? key : "";
  if (g_logo_key.empty()) {
    place_logo(nullptr);
    return;
  }
  const lv_image_dsc_t* dsc = images_get(g_logo_key.c_str());
  if (dsc) {
    place_logo(dsc);
  } else if (images_should_request(g_logo_key.c_str()) && g_on_image_request) {
    g_on_image_request(g_logo_key.c_str());
  }
}

void ui_image_ready(const char* key) {
  const lv_image_dsc_t* dsc = images_get(key);
  if (!dsc) return;
  if (!g_logo_key.empty() && g_logo_key == key) place_logo(dsc);
  for (auto* t : g_tiles) {
    if (t->image_key == key) show_image(t, dsc);
    if (t->kind == Kind::Widget && t->art_key == key) show_art(t, dsc);
  }
}

void ui_set_time(int64_t utc_epoch, int32_t offset_s, bool h24) {
  g_epoch = utc_epoch;
  g_epoch_ms = millis();
  g_offset = offset_s;
  g_h24 = h24;
  g_last_minute = -1;
  render_clock();
}

void ui_set_weather(const char* icon, const char* color, const char* temp, const char* detail) {
  if (!g_wx_icon) return;
  const bool show = temp && *temp;
  for (lv_obj_t* o : {g_wx_icon, g_wx_temp, g_wx_sep, g_wx_detail}) {
    if (show) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
  }
  if (!show) return;
  lv_label_set_text(g_wx_icon, glyph(icon));
  lv_obj_set_style_text_color(g_wx_icon, parse_color(color, kTextSecondary), 0);
  lv_label_set_text(g_wx_temp, temp);
  lv_label_set_text(g_wx_detail, detail ? detail : "");
  if (!detail || !*detail) lv_obj_add_flag(g_wx_detail, LV_OBJ_FLAG_HIDDEN);
}

void ui_set_widget(const char* id, JsonObjectConst data) {
  for (auto* t : g_tiles) {
    if (t->kind == Kind::Widget && t->id == id) update_widget(t, data);
  }
}

void ui_debug_next_page() {
  if (!g_pages.empty()) show_page((g_page + 1) % (int)g_pages.size());
}
