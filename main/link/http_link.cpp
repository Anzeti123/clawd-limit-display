#include "link/http_link.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/ip4_addr.h"
#include "mdns.h"
#include "model/usage.h"
#include "net/wifi.h"

static const char *TAG = "http_link";

struct Url {
  char host[64];
  int port;
  char path[96];
};

// http://host[:port]/path  (samo http, brez uporabnika/gesla)
static bool parse_url(const char *u, Url &out) {
  if (strncmp(u, "http://", 7) != 0) return false;
  u += 7;
  const char *slash = strchr(u, '/');
  const char *hostEnd = slash ? slash : u + strlen(u);
  const char *colon = (const char *)memchr(u, ':', hostEnd - u);
  const size_t hlen = (colon ? colon : hostEnd) - u;
  if (hlen == 0 || hlen >= sizeof(out.host)) return false;
  memcpy(out.host, u, hlen);
  out.host[hlen] = '\0';
  out.port = colon ? atoi(colon + 1) : 80;
  strlcpy(out.path, slash ? slash : "/", sizeof(out.path));
  return true;
}

// host.local -> IP prek mDNS; ostalo pusti (DNS/IP razreši http klient)
static bool resolve(const char *host, char *ip, size_t n) {
  const size_t len = strlen(host);
  if (len < 7 || strcmp(host + len - 6, ".local") != 0) {
    strlcpy(ip, host, n);
    return true;
  }
  char name[64];
  strlcpy(name, host, sizeof(name));
  name[len - 6] = '\0';
  esp_ip4_addr_t addr = {};
  if (mdns_query_a(name, 3000, &addr) != ESP_OK) return false;
  snprintf(ip, n, IPSTR, IP2STR(&addr));
  return true;
}

static bool fetch_once(const Url &url, const char *ip) {
  char full[160];
  snprintf(full, sizeof(full), "http://%s:%d%s", ip, url.port, url.path);
  esp_http_client_config_t cfg = {};
  cfg.url = full;
  cfg.timeout_ms = 5000;
  esp_http_client_handle_t c = esp_http_client_init(&cfg);
  if (!c) return false;
  bool ok = false;
  char body[768];
  if (esp_http_client_open(c, 0) == ESP_OK && esp_http_client_fetch_headers(c) >= 0 &&
      esp_http_client_get_status_code(c) == 200) {
    const int n = esp_http_client_read_response(c, body, sizeof(body) - 1);
    if (n > 0) {
      body[n] = '\0';
      UsageData d;
      ok = usage_parse(body, d);
      if (ok) usage_store(d);
    }
  }
  esp_http_client_cleanup(c);
  return ok;
}

static void http_task(void *) {
  Url url;
  if (!parse_url(CONFIG_CLAWD_BRIDGE_URL, url)) {
    ESP_LOGE(TAG, "napacen CLAWD_BRIDGE_URL: %s", CONFIG_CLAWD_BRIDGE_URL);
    vTaskDelete(nullptr);
  }
  char ip[64] = "";
  for (;;) {
    if (!wifi_wait_connected(60000)) continue;
    if (!ip[0] && !resolve(url.host, ip, sizeof(ip))) {
      ESP_LOGW(TAG, "ne najdem %s", url.host);
      vTaskDelay(pdMS_TO_TICKS(5000));
      continue;
    }
    if (!fetch_once(url, ip)) {
      ESP_LOGW(TAG, "branje %s ni uspelo", ip);
      ip[0] = '\0';  // naslednjič ponovno razreši (Pi je morda dobil nov IP)
      vTaskDelay(pdMS_TO_TICKS(5000));
      continue;
    }
    vTaskDelay(pdMS_TO_TICKS(CONFIG_CLAWD_POLL_S * 1000));
  }
}

void http_link_start() {
  if (!wifi_configured()) return;
  xTaskCreate(http_task, "http_link", 6144, nullptr, 4, nullptr);
}
