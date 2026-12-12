#ifdef DISPLAY_ST7262_PAR

#include <esp32_smartdisplay.h>
#include <esp_lcd_panel_rgb.h>
#include <esp_lcd_panel_ops.h>
#include <lvgl_panel_common.h>
#include <esp_idf_version.h>

#ifndef ST7262_BOUNCE_BUFFER_PX
#define ST7262_BOUNCE_BUFFER_PX (DISPLAY_WIDTH * 10)
#endif

#if ESP_IDF_VERSION_MAJOR >= 5
#include <esp_private/cache_utils.h>
#include <esp_heap_caps.h>

// pocket-pet patch: "no framebuffer" mode. The driver only owns two small
// bounce buffers in internal RAM; we keep the framebuffer in PSRAM ourselves and
// fill the bounce buffers from an IRAM interrupt callback.
//
// Why not let the driver own the framebuffer? Its bounce-buffer ISR then reads
// PSRAM while flash is being accessed (cache disabled) and the chip panics,
// unless ESP-IDF is rebuilt with SPIRAM_XIP_FROM_PSRAM. Here we simply skip a
// refill while the cache is off; at worst a few lines repeat for a few ms.
static DRAM_ATTR uint8_t *s_fb;

// khari patch: refill health counters and a cache preload of the next rows.
// A refill that takes longer than one refill period lets the panel show stale rows
// (rows from further up the screen). Preloading the next block into the data cache
// while the panel shows this one (as ESP-IDF's own framebuffer mode does) makes the
// next copy come from cache instead of waiting on PSRAM.
#include <esp_cpu.h>
#include <esp32s3/rom/cache.h>
#define REFILL_CYCLES ((uint32_t)((uint64_t)240000000ULL * (ST7262_BOUNCE_BUFFER_PX / DISPLAY_WIDTH) * \
    (DISPLAY_WIDTH + ST7262_PANEL_CONFIG_TIMINGS_HSYNC_PULSE_WIDTH + ST7262_PANEL_CONFIG_TIMINGS_HSYNC_BACK_PORCH + \
     ST7262_PANEL_CONFIG_TIMINGS_HSYNC_FRONT_PORCH) / ST7262_PANEL_CONFIG_TIMINGS_PCLK_HZ))
static DRAM_ATTR volatile uint32_t s_fills, s_slow, s_skips, s_max_cycles;
static DRAM_ATTR volatile bool s_preload = true;

// Gap between one refill starting and the next (within a frame): if the interrupt
// starts late, the gap grows past one refill period even when each refill is quick.
static DRAM_ATTR volatile uint32_t s_last_start, s_max_gap, s_late;

void st7262_refill_stats(uint32_t *fills, uint32_t *slow, uint32_t *skips, uint32_t *max_pct)
{
    *fills = s_fills; *slow = s_slow; *skips = s_skips; *max_pct = s_max_cycles * 100 / REFILL_CYCLES;
    s_fills = s_slow = s_skips = s_max_cycles = 0;
}

void st7262_set_preload(bool on) { s_preload = on; }

// khari patch: ESP-IDF 5.3 bounce-buffer desync fix.
// The driver picks the bounce buffer to refill from a running EOF count
// (bounce_buffer[bb_eof_count % 2]). With CONFIG_LCD_RGB_RESTART_IN_VSYNC=y that
// count is never reset, yet every frame restarts the DMA at buffer 0. One frame with
// an odd number of EOFs (easy while the CPU is busy at startup) flips it for good:
// from then on each refill goes into the buffer the panel is reading at that moment,
// so the start of every 10-row block shows stale pixels (lines on the left over
// pictures and text) until another odd frame flips it back.
// The fix: block k of the frame always lives in buffer k % 2, so write it there,
// whichever buffer the driver passed. The first two fills after start are
// bounce_buffer[0] (position 0) and bounce_buffer[1], which tells us their addresses.
static DRAM_ATTR uint8_t *s_bb[2];
static DRAM_ATTR volatile uint32_t s_redirects;

uint32_t st7262_redirects(void) { uint32_t n = s_redirects; s_redirects = 0; return n; }

void st7262_gap_stats(uint32_t *late, uint32_t *max_gap_pct)
{
    *late = s_late; *max_gap_pct = s_max_gap * 100 / REFILL_CYCLES;
    s_late = s_max_gap = 0;
}

static bool IRAM_ATTR st7262_bounce_fill(esp_lcd_panel_handle_t panel, void *bounce_buf, int pos_px, int len_bytes, void *user_ctx)
{
    const uint32_t t0 = esp_cpu_get_cycle_count();
    s_fills++;
    uint8_t *buf = (uint8_t *)bounce_buf;
    if (!s_bb[0])
    {
        if (pos_px == 0) s_bb[0] = buf;
    }
    else if (!s_bb[1])
    {
        if (buf != s_bb[0]) s_bb[1] = buf;
    }
    else
    {
        uint8_t *want = s_bb[(pos_px / ST7262_BOUNCE_BUFFER_PX) & 1];
        if (want != buf)
        {
            buf = want;
            s_redirects++;
        }
    }
    if (pos_px != 0)
    {
        const uint32_t gap = t0 - s_last_start;
        if (gap > s_max_gap) s_max_gap = gap;
        if (gap > REFILL_CYCLES * 3 / 2) s_late++;
    }
    s_last_start = t0;
    if (spi_flash_cache_enabled())
    {
        memcpy(buf, s_fb + pos_px * 2, len_bytes);
        if (s_preload)
        {
            int next = pos_px * 2 + len_bytes;
            if (next >= DISPLAY_WIDTH * DISPLAY_HEIGHT * 2) next = 0;
            Cache_Start_DCache_Preload((uint32_t)(s_fb + next), len_bytes, 0);
        }
    }
    else
        s_skips++;
    const uint32_t dt = esp_cpu_get_cycle_count() - t0;
    if (dt > s_max_cycles) s_max_cycles = dt;
    if (dt > REFILL_CYCLES * 9 / 10) s_slow++;
    return false;
}

// khari patch: the framebuffer as shown (800x480 RGB565), for screenshots over serial.
const uint8_t *st7262_framebuffer(void) { return s_fb; }

// How much LVGL redraws: flushes and pixels since the last call.
static uint32_t s_flushes, s_flush_px, s_flush_y1 = 0xFFFF, s_flush_y2;
void st7262_flush_stats(uint32_t *flushes, uint32_t *px, uint32_t *y1, uint32_t *y2)
{
    *flushes = s_flushes; *px = s_flush_px; *y1 = s_flush_y1; *y2 = s_flush_y2;
    s_flushes = s_flush_px = s_flush_y2 = 0; s_flush_y1 = 0xFFFF;
}

// Copy the rendered area into our PSRAM framebuffer.
static void lv_flush_rgb_sync(lv_display_t *display, const lv_area_t *area, uint8_t *px_map)
{
    const int32_t w = lv_area_get_width(area);
    const int32_t h = lv_area_get_height(area);
    s_flushes++;
    s_flush_px += w * h;
    if ((uint32_t)area->y1 < s_flush_y1) s_flush_y1 = area->y1;
    if ((uint32_t)area->y2 > s_flush_y2) s_flush_y2 = area->y2;
    const uint32_t src_stride = lv_draw_buf_width_to_stride(w, lv_display_get_color_format(display));
    for (int32_t y = 0; y < h; y++)
        memcpy(s_fb + ((area->y1 + y) * DISPLAY_WIDTH + area->x1) * 2, px_map + y * src_stride, w * 2);
    lv_display_flush_ready(display);
}
#endif

lv_display_t *lvgl_lcd_init()
{
    lv_display_t *display = lvgl_create_display();
    log_v("display: %p", display);

    // Create direct_io panel handle
    const esp_lcd_rgb_panel_config_t rgb_panel_config = {
        .clk_src = ST7262_PANEL_CONFIG_CLK_SRC,
        .timings = {
            .pclk_hz = ST7262_PANEL_CONFIG_TIMINGS_PCLK_HZ,
            .h_res = ST7262_PANEL_CONFIG_TIMINGS_H_RES,
            .v_res = ST7262_PANEL_CONFIG_TIMINGS_V_RES,
            .hsync_pulse_width = ST7262_PANEL_CONFIG_TIMINGS_HSYNC_PULSE_WIDTH,
            .hsync_back_porch = ST7262_PANEL_CONFIG_TIMINGS_HSYNC_BACK_PORCH,
            .hsync_front_porch = ST7262_PANEL_CONFIG_TIMINGS_HSYNC_FRONT_PORCH,
            .vsync_pulse_width = ST7262_PANEL_CONFIG_TIMINGS_VSYNC_PULSE_WIDTH,
            .vsync_back_porch = ST7262_PANEL_CONFIG_TIMINGS_VSYNC_BACK_PORCH,
            .vsync_front_porch = ST7262_PANEL_CONFIG_TIMINGS_VSYNC_FRONT_PORCH,
            .flags = {
                .hsync_idle_low = ST7262_PANEL_CONFIG_TIMINGS_FLAGS_HSYNC_IDLE_LOW,
                .vsync_idle_low = ST7262_PANEL_CONFIG_TIMINGS_FLAGS_VSYNC_IDLE_LOW,
                .de_idle_high = ST7262_PANEL_CONFIG_TIMINGS_FLAGS_DE_IDLE_HIGH,
                .pclk_active_neg = ST7262_PANEL_CONFIG_TIMINGS_FLAGS_PCLK_ACTIVE_NEG,
                .pclk_idle_high = ST7262_PANEL_CONFIG_TIMINGS_FLAGS_PCLK_IDLE_HIGH}},
        .data_width = ST7262_PANEL_CONFIG_DATA_WIDTH,
        .sram_trans_align = ST7262_PANEL_CONFIG_SRAM_TRANS_ALIGN,
        .psram_trans_align = ST7262_PANEL_CONFIG_PSRAM_TRANS_ALIGN,
        .hsync_gpio_num = ST7262_PANEL_CONFIG_HSYNC,
        .vsync_gpio_num = ST7262_PANEL_CONFIG_VSYNC,
        .de_gpio_num = ST7262_PANEL_CONFIG_DE,
        .pclk_gpio_num = ST7262_PANEL_CONFIG_PCLK,
        // LV_COLOR_16_SWAP is handled by mapping of the data
        .data_gpio_nums = {ST7262_PANEL_CONFIG_DATA_R0, ST7262_PANEL_CONFIG_DATA_R1, ST7262_PANEL_CONFIG_DATA_R2, ST7262_PANEL_CONFIG_DATA_R3, ST7262_PANEL_CONFIG_DATA_R4, ST7262_PANEL_CONFIG_DATA_G0, ST7262_PANEL_CONFIG_DATA_G1, ST7262_PANEL_CONFIG_DATA_G2, ST7262_PANEL_CONFIG_DATA_G3, ST7262_PANEL_CONFIG_DATA_G4, ST7262_PANEL_CONFIG_DATA_G5, ST7262_PANEL_CONFIG_DATA_B0, ST7262_PANEL_CONFIG_DATA_B1, ST7262_PANEL_CONFIG_DATA_B2, ST7262_PANEL_CONFIG_DATA_B3, ST7262_PANEL_CONFIG_DATA_B4},
        .disp_gpio_num = ST7262_PANEL_CONFIG_DISP,
#if ESP_IDF_VERSION_MAJOR >= 5
        // pocket-pet patch: a bounce buffer in internal RAM feeds the panel, so
        // PSRAM contention no longer makes the image jump or lose colour.
        .bounce_buffer_size_px = ST7262_BOUNCE_BUFFER_PX,
#else
        .on_frame_trans_done = lvgl_panel_frame_trans_done,
        .user_ctx = display,
#endif
#if ESP_IDF_VERSION_MAJOR >= 5
        .flags = {.disp_active_low = ST7262_PANEL_CONFIG_FLAGS_DISP_ACTIVE_LOW, .no_fb = 1}};
#else
        .flags = {.disp_active_low = ST7262_PANEL_CONFIG_FLAGS_DISP_ACTIVE_LOW, .relax_on_idle = ST7262_PANEL_CONFIG_FLAGS_RELAX_ON_IDLE, .fb_in_psram = ST7262_PANEL_CONFIG_FLAGS_FB_IN_PSRAM}};
#endif
    log_d("refresh rate: %d Hz", (ST7262_PANEL_CONFIG_TIMINGS_PCLK_HZ * ST7262_PANEL_CONFIG_DATA_WIDTH) / (ST7262_PANEL_CONFIG_TIMINGS_H_RES + ST7262_PANEL_CONFIG_TIMINGS_HSYNC_PULSE_WIDTH + ST7262_PANEL_CONFIG_TIMINGS_HSYNC_BACK_PORCH + ST7262_PANEL_CONFIG_TIMINGS_HSYNC_FRONT_PORCH) / (ST7262_PANEL_CONFIG_TIMINGS_V_RES + ST7262_PANEL_CONFIG_TIMINGS_VSYNC_PULSE_WIDTH + ST7262_PANEL_CONFIG_TIMINGS_VSYNC_BACK_PORCH + ST7262_PANEL_CONFIG_TIMINGS_VSYNC_FRONT_PORCH) / SOC_LCD_RGB_DATA_WIDTH);
    esp_lcd_panel_handle_t panel_handle;
#if ESP_IDF_VERSION_MAJOR >= 5
    s_fb = heap_caps_calloc(1, DISPLAY_WIDTH * DISPLAY_HEIGHT * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    assert(s_fb != NULL);
#endif
    ESP_ERROR_CHECK(esp_lcd_new_rgb_panel(&rgb_panel_config, &panel_handle));
#if ESP_IDF_VERSION_MAJOR >= 5
    const esp_lcd_rgb_panel_event_callbacks_t callbacks = {.on_bounce_empty = st7262_bounce_fill};
    ESP_ERROR_CHECK(esp_lcd_rgb_panel_register_event_callbacks(panel_handle, &callbacks, NULL));
#endif

    lvgl_setup_panel(panel_handle);
    display->user_data = panel_handle;
#if ESP_IDF_VERSION_MAJOR >= 5
    display->flush_cb = lv_flush_rgb_sync;
#else
    display->flush_cb = lv_flush_software;
#endif
    return display;
}

#endif