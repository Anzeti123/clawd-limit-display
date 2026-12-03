#pragma once
#include <stdint.h>

// WiFi STA + mDNS (ime iz CONFIG_CLAWD_HOSTNAME). Samodejno se ponovno poveže.
void wifi_start();
bool wifi_configured();             // SSID nastavljen v sdkconfig
bool wifi_connected();              // ima IP
bool wifi_wait_connected(uint32_t timeout_ms);
int wifi_rssi();                    // dBm, 0 če ni povezave
