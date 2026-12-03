#include "net/wifi.h"

#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "mdns.h"
#include "nvs_flash.h"

static const char *TAG = "wifi";
static EventGroupHandle_t s_events;
static const EventBits_t BIT_UP = BIT0;
static esp_timer_handle_t s_retry;
static uint32_t s_backoff_ms = 1000;

static void retry_cb(void *) { esp_wifi_connect(); }

static void on_event(void *, esp_event_base_t base, int32_t id, void *data) {
  if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
    esp_wifi_connect();
  } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
    xEventGroupClearBits(s_events, BIT_UP);
    auto *e = (wifi_event_sta_disconnected_t *)data;
    ESP_LOGW(TAG, "prekinjeno (razlog %d), ponovno cez %lu ms", e->reason, (unsigned long)s_backoff_ms);
    esp_timer_start_once(s_retry, (uint64_t)s_backoff_ms * 1000);
    s_backoff_ms = s_backoff_ms < 30000 ? s_backoff_ms * 2 : 30000;
  } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
    auto *e = (ip_event_got_ip_t *)data;
    ESP_LOGW(TAG, "IP " IPSTR, IP2STR(&e->ip_info.ip));
    s_backoff_ms = 1000;
    xEventGroupSetBits(s_events, BIT_UP);
  }
}

bool wifi_configured() { return CONFIG_CLAWD_WIFI_SSID[0] != '\0'; }

void wifi_start() {
  s_events = xEventGroupCreate();

  esp_err_t err = nvs_flash_init();  // WiFi driver hrani kalibracijo v NVS
  if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    ESP_ERROR_CHECK(nvs_flash_erase());
    err = nvs_flash_init();
  }
  ESP_ERROR_CHECK(err);
  ESP_ERROR_CHECK(esp_netif_init());
  ESP_ERROR_CHECK(esp_event_loop_create_default());

  if (!wifi_configured()) {
    ESP_LOGE(TAG, "SSID ni nastavljen (sdkconfig.secrets / menuconfig) - WiFi izklopljen");
    return;
  }

  esp_netif_t *netif = esp_netif_create_default_wifi_sta();
  esp_netif_set_hostname(netif, CONFIG_CLAWD_HOSTNAME);

  wifi_init_config_t icfg = WIFI_INIT_CONFIG_DEFAULT();
  ESP_ERROR_CHECK(esp_wifi_init(&icfg));
  ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, nullptr));
  ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, nullptr));

  esp_timer_create_args_t targs = {};
  targs.callback = retry_cb;
  targs.name = "wifi_retry";
  ESP_ERROR_CHECK(esp_timer_create(&targs, &s_retry));

  wifi_config_t wc = {};
  strlcpy((char *)wc.sta.ssid, CONFIG_CLAWD_WIFI_SSID, sizeof(wc.sta.ssid));
  strlcpy((char *)wc.sta.password, CONFIG_CLAWD_WIFI_PASSWORD, sizeof(wc.sta.password));
  wc.sta.threshold.authmode = CONFIG_CLAWD_WIFI_PASSWORD[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
  wc.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;

  ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
  ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
  ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wc));
  ESP_ERROR_CHECK(esp_wifi_start());
  // Super Mini: pri polni moči se pogosto ne poveže (glej Kconfig)
  ESP_ERROR_CHECK(esp_wifi_set_max_tx_power(CONFIG_CLAWD_WIFI_TX_POWER));
  // Napajanje iz USB: brez varčevanja, da sta OTA in HTTP odzivna
  esp_wifi_set_ps(WIFI_PS_NONE);

  ESP_ERROR_CHECK(mdns_init());
  mdns_hostname_set(CONFIG_CLAWD_HOSTNAME);
  mdns_instance_name_set("Clawd limit display");
  mdns_service_add(nullptr, "_http", "_tcp", 80, nullptr, 0);
}

bool wifi_connected() { return s_events && (xEventGroupGetBits(s_events) & BIT_UP); }

bool wifi_wait_connected(uint32_t timeout_ms) {
  if (!wifi_configured()) return false;
  return xEventGroupWaitBits(s_events, BIT_UP, pdFALSE, pdTRUE, pdMS_TO_TICKS(timeout_ms)) & BIT_UP;
}

int wifi_rssi() {
  wifi_ap_record_t ap;
  return (wifi_connected() && esp_wifi_sta_get_ap_info(&ap) == ESP_OK) ? ap.rssi : 0;
}
