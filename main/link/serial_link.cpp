#include "link/serial_link.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>

#include "driver/usb_serial_jtag.h"
#include "esp_err.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

uint32_t now_ms() { return (uint32_t)(esp_timer_get_time() / 1000); }

static UsageData latest;
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

// Protokol je naš in raven (brez gnezdenja), zato zadošča preprosto iskanje ključa.
static bool get_num(const char *s, const char *key, double &out) {
  char pat[32];
  snprintf(pat, sizeof(pat), "\"%s\"", key);
  const char *p = strstr(s, pat);
  if (!p) return false;
  p = strchr(p + strlen(pat), ':');
  if (!p) return false;
  char *end = nullptr;
  out = strtod(p + 1, &end);
  return end != p + 1;
}

// "key":"vrednost" -> out (brez escape znakov; zadošča za ime modela)
static void get_str(const char *s, const char *key, char *out, size_t n) {
  out[0] = '\0';
  char pat[32];
  snprintf(pat, sizeof(pat), "\"%s\"", key);
  const char *p = strstr(s, pat);
  if (!p || !(p = strchr(p + strlen(pat), ':')) || !(p = strchr(p, '"'))) return;
  const char *e = strchr(++p, '"');
  if (!e) return;
  const size_t len = std::min<size_t>(e - p, n - 1);
  memcpy(out, p, len);
  out[len] = '\0';
}

static bool parse(const char *s, UsageData &d) {
  double v;
  bool any = false;
  if (get_num(s, "s5h", v)) { d.s5h = (float)v; any = true; }
  if (get_num(s, "w7d", v)) { d.w7d = (float)v; any = true; }
  if (!any) return false;
  d.s5hResetS = get_num(s, "s5h_reset_s", v) ? (int32_t)v : -1;
  d.w7dResetS = get_num(s, "w7d_reset_s", v) ? (int32_t)v : -1;
  d.bridgeAgeS = get_num(s, "age_s", v) ? (int32_t)v : -1;
  get_str(s, "model", d.model, sizeof(d.model));
  d.rxMs = now_ms();
  d.valid = true;
  return true;
}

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
        if (parse(line, d)) {
          taskENTER_CRITICAL(&mux);
          latest = d;
          taskEXIT_CRITICAL(&mux);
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

void serial_link_get(UsageData &out) {
  taskENTER_CRITICAL(&mux);
  out = latest;
  taskEXIT_CRITICAL(&mux);
}
