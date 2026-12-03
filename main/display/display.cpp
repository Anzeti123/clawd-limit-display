#include "display/display.h"

#include "config/pins.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "esp_err.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_lvgl_port.h"

static constexpr spi_host_device_t LCD_HOST = SPI2_HOST;
static constexpr uint32_t BUF_LINES = 20;  // delni buffer: 320 x 20 px

// 255 = polna svetlost (pri 8-bit LEDC je 100 % duty = 256)
static uint32_t to_duty(uint8_t b) { return b == 255 ? 256 : b; }

static void backlight_init(uint8_t duty) {
  ledc_timer_config_t t = {};
  t.speed_mode = LEDC_LOW_SPEED_MODE;
  t.duty_resolution = LEDC_TIMER_8_BIT;
  t.timer_num = LEDC_TIMER_0;
  t.freq_hz = 5000;
  t.clk_cfg = LEDC_AUTO_CLK;
  ESP_ERROR_CHECK(ledc_timer_config(&t));

  ledc_channel_config_t c = {};
  c.gpio_num = PIN_TFT_BL;
  c.speed_mode = LEDC_LOW_SPEED_MODE;
  c.channel = LEDC_CHANNEL_0;
  c.timer_sel = LEDC_TIMER_0;
  c.duty = to_duty(duty);
  c.hpoint = 0;
  ESP_ERROR_CHECK(ledc_channel_config(&c));
}

void display_set_brightness(uint8_t brightness) {
  ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, to_duty(brightness));
  ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

lv_display_t *display_init(uint8_t brightness) {
  // SPI vodilo
  spi_bus_config_t bus = {};
  bus.sclk_io_num = PIN_TFT_SCLK;
  bus.mosi_io_num = PIN_TFT_MOSI;
  bus.miso_io_num = -1;
  bus.quadwp_io_num = -1;
  bus.quadhd_io_num = -1;
  bus.max_transfer_sz = TFT_WIDTH * BUF_LINES * sizeof(uint16_t);
  ESP_ERROR_CHECK(spi_bus_initialize(LCD_HOST, &bus, SPI_DMA_CH_AUTO));

  // Panel IO (DC/CS) na SPI
  esp_lcd_panel_io_handle_t io = nullptr;
  esp_lcd_panel_io_spi_config_t io_cfg = {};
  io_cfg.dc_gpio_num = PIN_TFT_DC;
  io_cfg.cs_gpio_num = PIN_TFT_CS;
  io_cfg.pclk_hz = TFT_SPI_HZ;
  io_cfg.lcd_cmd_bits = 8;
  io_cfg.lcd_param_bits = 8;
  io_cfg.spi_mode = 0;
  io_cfg.trans_queue_depth = 10;
  ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)LCD_HOST, &io_cfg, &io));

  // Gonilnik ST7789
  esp_lcd_panel_handle_t panel = nullptr;
  esp_lcd_panel_dev_config_t pc = {};
  pc.reset_gpio_num = PIN_TFT_RST;
  pc.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB;
  pc.bits_per_pixel = 16;
  ESP_ERROR_CHECK(esp_lcd_new_panel_st7789(io, &pc, &panel));
  ESP_ERROR_CHECK(esp_lcd_panel_reset(panel));
  ESP_ERROR_CHECK(esp_lcd_panel_init(panel));
  ESP_ERROR_CHECK(esp_lcd_panel_invert_color(panel, TFT_INVERT));
  ESP_ERROR_CHECK(esp_lcd_panel_set_gap(panel, TFT_GAP_X, TFT_GAP_Y));
  ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(panel, true));

  // LVGL (lastni task + timer)
  const lvgl_port_cfg_t lp = ESP_LVGL_PORT_INIT_CONFIG();
  ESP_ERROR_CHECK(lvgl_port_init(&lp));

  lvgl_port_display_cfg_t dc = {};
  dc.io_handle = io;
  dc.panel_handle = panel;
  dc.buffer_size = TFT_WIDTH * BUF_LINES;
  dc.double_buffer = true;
  dc.hres = TFT_WIDTH;
  dc.vres = TFT_HEIGHT;
  dc.monochrome = false;
  dc.color_format = LV_COLOR_FORMAT_RGB565;
  dc.rotation.swap_xy = true;  // ležeče
  dc.rotation.mirror_x = TFT_MIRROR_X;
  dc.rotation.mirror_y = TFT_MIRROR_Y;
  dc.flags.buff_dma = true;
  dc.flags.swap_bytes = true;  // ST7789 pričakuje big-endian RGB565
  lv_display_t *disp = lvgl_port_add_disp(&dc);

  backlight_init(brightness);
  return disp;
}
