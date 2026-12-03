#include "ota/ota_server.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>

#include "esp_app_desc.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "model/usage.h"
#include "net/wifi.h"

static const char *TAG = "ota";
static volatile int s_progress = -1;

int ota_progress() { return s_progress; }

static esp_err_t root_get(httpd_req_t *r) {
  UsageData d;
  usage_get(d);
  const esp_partition_t *run = esp_ota_get_running_partition();
  char buf[256];
  snprintf(buf, sizeof(buf),
           "{\"version\":\"%s\",\"partition\":\"%s\",\"uptime_s\":%llu,\"rssi\":%d,"
           "\"data_valid\":%s,\"data_age_s\":%ld,\"s5h\":%.1f,\"w7d\":%.1f}\n",
           esp_app_get_description()->version, run ? run->label : "?",
           (unsigned long long)(esp_timer_get_time() / 1000000), wifi_rssi(), d.valid ? "true" : "false",
           d.valid ? (long)((now_ms() - d.rxMs) / 1000 + std::max<int32_t>(0, d.bridgeAgeS)) : -1L,
           d.s5h, d.w7d);
  httpd_resp_set_type(r, "application/json");
  return httpd_resp_sendstr(r, buf);
}

static esp_err_t ota_post(httpd_req_t *r) {
  if (CONFIG_CLAWD_OTA_TOKEN[0] == '\0') {
    return httpd_resp_send_err(r, HTTPD_403_FORBIDDEN, "OTA onemogocen (CLAWD_OTA_TOKEN ni nastavljen)");
  }
  char tok[96];
  if (httpd_req_get_hdr_value_str(r, "X-OTA-Token", tok, sizeof(tok)) != ESP_OK ||
      strcmp(tok, CONFIG_CLAWD_OTA_TOKEN) != 0) {
    return httpd_resp_send_err(r, HTTPD_403_FORBIDDEN, "napacen X-OTA-Token");
  }
  const esp_partition_t *part = esp_ota_get_next_update_partition(nullptr);
  if (!part || r->content_len == 0 || r->content_len > part->size) {
    return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "manjka firmware ali je prevelik");
  }

  esp_ota_handle_t h;
  if (esp_ota_begin(part, OTA_WITH_SEQUENTIAL_WRITES, &h) != ESP_OK) {
    return httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, "esp_ota_begin");
  }
  ESP_LOGW(TAG, "OTA %u B -> %s", (unsigned)r->content_len, part->label);

  static char buf[2048];  // static: ne na skladu httpd naloge
  size_t done = 0;
  int timeouts = 0;
  s_progress = 0;
  while (done < r->content_len) {
    const int n = httpd_req_recv(r, buf, std::min(sizeof(buf), r->content_len - done));
    if (n == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts < 5) continue;
    if (n <= 0 || esp_ota_write(h, buf, n) != ESP_OK) {
      esp_ota_abort(h);
      s_progress = -1;
      return httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, "prenos/zapis prekinjen");
    }
    done += n;
    timeouts = 0;
    s_progress = (int)(done * 100 / r->content_len);
  }

  if (esp_ota_end(h) != ESP_OK) {  // preveri glavo in SHA slike
    s_progress = -1;
    return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "neveljavna slika firmware");
  }
  if (esp_ota_set_boot_partition(part) != ESP_OK) {
    s_progress = -1;
    return httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, "esp_ota_set_boot_partition");
  }
  httpd_resp_sendstr(r, "ok - ponovni zagon\n");
  vTaskDelay(pdMS_TO_TICKS(500));
  esp_restart();
  return ESP_OK;
}

void ota_server_start() {
  httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
  cfg.stack_size = 6144;
  cfg.recv_wait_timeout = 10;
  httpd_handle_t srv = nullptr;
  if (httpd_start(&srv, &cfg) != ESP_OK) {
    ESP_LOGE(TAG, "httpd_start ni uspel");
    return;
  }
  httpd_uri_t root = {};
  root.uri = "/";
  root.method = HTTP_GET;
  root.handler = root_get;
  httpd_register_uri_handler(srv, &root);
  httpd_uri_t ota = {};
  ota.uri = "/ota";
  ota.method = HTTP_POST;
  ota.handler = ota_post;
  httpd_register_uri_handler(srv, &ota);
}

static void confirm_task(void *) {
  if (wifi_wait_connected(90000)) {
    esp_ota_mark_app_valid_cancel_rollback();
    ESP_LOGW(TAG, "nova verzija potrjena");
  } else {
    ESP_LOGE(TAG, "nova verzija ni prisla na WiFi - vracam prejsnjo");
    esp_ota_mark_app_invalid_rollback_and_reboot();
  }
  vTaskDelete(nullptr);
}

void ota_confirm_or_rollback_async() {
  esp_ota_img_states_t st;
  const esp_partition_t *run = esp_ota_get_running_partition();
  if (run && esp_ota_get_state_partition(run, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) {
    xTaskCreate(confirm_task, "ota_confirm", 3072, nullptr, 3, nullptr);
  }
}
