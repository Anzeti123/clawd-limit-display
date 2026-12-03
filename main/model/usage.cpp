#include "model/usage.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>

#include "esp_timer.h"
#include "freertos/FreeRTOS.h"

uint32_t now_ms() { return (uint32_t)(esp_timer_get_time() / 1000); }

static UsageData latest;
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

// Protokol je naš in raven (brez gnezdenja), zato zadošča preprosto iskanje ključa.
// "key":null ali manjkajoč ključ -> false.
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
  if (!p || !(p = strchr(p + strlen(pat), ':'))) return;
  while (*++p == ' ') {}
  if (*p != '"') return;  // null ali številka
  const char *e = strchr(++p, '"');
  if (!e) return;
  const size_t len = std::min<size_t>(e - p, n - 1);
  memcpy(out, p, len);
  out[len] = '\0';
}

bool usage_parse(const char *s, UsageData &d) {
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

void usage_store(const UsageData &d) {
  taskENTER_CRITICAL(&mux);
  latest = d;
  taskEXIT_CRITICAL(&mux);
}

void usage_get(UsageData &out) {
  taskENTER_CRITICAL(&mux);
  out = latest;
  taskEXIT_CRITICAL(&mux);
}
