#include "display/display.h"
#include "esp_lvgl_port.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "link/serial_link.h"
#include "model/usage.h"
#include "ui/ui.h"

extern "C" void app_main(void) {
  display_init(255);

  lvgl_port_lock(0);
  ui_create();
  lvgl_port_unlock();

  serial_link_start();

  UsageData d;
  for (;;) {
    serial_link_get(d);
    if (lvgl_port_lock(100)) {
      ui_update(d);
      lvgl_port_unlock();
    }
    vTaskDelay(pdMS_TO_TICKS(250));
  }
}
