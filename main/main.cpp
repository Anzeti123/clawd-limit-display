#include "display/display.h"
#include "esp_lvgl_port.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "link/http_link.h"
#include "link/serial_link.h"
#include "model/usage.h"
#include "net/wifi.h"
#include "ota/ota_server.h"
#include "ui/ui.h"

extern "C" void app_main(void) {
  display_init(255);

  lvgl_port_lock(0);
  ui_create();
  lvgl_port_unlock();

  serial_link_start();          // rezervni kanal po USB
  wifi_start();
  ota_confirm_or_rollback_async();
  ota_server_start();
  http_link_start();            // glavni kanal: bridge na Pi-ju prek WiFi

  UsageData d;
  for (;;) {
    usage_get(d);
    if (lvgl_port_lock(100)) {
      ui_update(d, wifi_connected(), ota_progress());
      lvgl_port_unlock();
    }
    vTaskDelay(pdMS_TO_TICKS(250));
  }
}
