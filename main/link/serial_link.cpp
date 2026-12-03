#include "link/serial_link.h"

#include <string.h>

#include "driver/usb_serial_jtag.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "model/usage.h"

static void reply(const char *msg) { usb_serial_jtag_write_bytes(msg, strlen(msg), pdMS_TO_TICKS(20)); }

static void link_task(void *) {
  char line[256];
  size_t len = 0;
  uint8_t buf[64];
  for (;;) {
    const int n = usb_serial_jtag_read_bytes(buf, sizeof(buf), pdMS_TO_TICKS(100));
    for (int i = 0; i < n; i++) {
      const char c = (char)buf[i];
      if (c == '\n' || c == '\r') {
        if (len == 0) continue;
        line[len] = '\0';
        len = 0;
        UsageData d;
        if (usage_parse(line, d)) {
          usage_store(d);
          reply("ok\n");
        } else {
          reply("err\n");
        }
      } else if (len < sizeof(line) - 1) {
        line[len++] = c;
      } else {
        len = 0;  // predolga vrstica -> zavrzi
      }
    }
  }
}

void serial_link_start() {
  usb_serial_jtag_driver_config_t cfg = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
  ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&cfg));
  xTaskCreate(link_task, "link", 4096, nullptr, 5, nullptr);
}
