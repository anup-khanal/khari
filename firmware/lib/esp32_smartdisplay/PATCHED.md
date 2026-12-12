# Local patch

Copy of https://github.com/rzeldent/esp32-smartdisplay at commit 38e9ebabe3e4044159c4e95192d432607ed70588 (v2.1.2).

Change: `include/lvgl_panel_common.h` ignores `ESP_ERR_NOT_SUPPORTED` from
`esp_lcd_panel_disp_on_off()`. On Arduino-ESP32 2.x (ESP-IDF 4.4) RGB panels without a
DISP pin return that error, which crashed the board at boot (ESP32-8048S050C).

Change 2 (ESP-IDF 5 / Arduino 3): `src/lvgl_panel_st7262_par.c` uses the IDF 5 RGB API in
"no framebuffer" mode with a bounce buffer (`ST7262_BOUNCE_BUFFER_PX`, default 10 lines).
The panel is fed from internal RAM, which removes the image jumps / colour flashes. We keep the
framebuffer in PSRAM ourselves and fill the bounce buffers from an IRAM callback that skips the
refill while the flash cache is disabled. (With a driver-owned PSRAM framebuffer the ISR reads
PSRAM during flash access and the chip panics, unless ESP-IDF is rebuilt with
SPIRAM_XIP_FROM_PSRAM.) The IDF 4.4 path is unchanged.

Change 3 (macropad): `src/lvgl_panel_st7262_par.c` double-buffers the PSRAM framebuffer.
Strips go to a hidden back buffer; on the last flush of a refresh the bounce-buffer ISR
switches to it at the start of the next panel frame, then the changed rectangle is copied
into the other buffer. Removes tearing when large areas redraw (page changes).

Change 3 (Khari): `st7262_framebuffer()` returns the PSRAM framebuffer, so the firmware can
send a screenshot over serial (`tools/screenshot.py`).

Change 4 (Khari): the refill callback preloads the next block of rows into the data cache
(`Cache_Start_DCache_Preload`), like ESP-IDF's own framebuffer mode, and keeps refill stats
(`st7262_refill_stats`, `st7262_set_preload`).
