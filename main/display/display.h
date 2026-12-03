#pragma once
#include <stdint.h>

#include "lvgl.h"

// Inicializira SPI, ST7789 (esp_lcd), osvetlitev in LVGL (esp_lvgl_port).
// LVGL teče v svojem tasku; klice LVGL iz drugih taskov ovij z lvgl_port_lock()/unlock().
lv_display_t *display_init(uint8_t brightness);
void display_set_brightness(uint8_t brightness);
