#include "ui/ui.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>

#include "lvgl.h"

// Postavitev "C": velika številka 5h, stolpec s črto tempa, spodaj tedenski limit.
// Fonti so generirani (Montserrat + čšž), glej ui/fonts/README.md.

extern "C" {  // fonti so C datoteke
LV_FONT_DECLARE(font_mont_16);
LV_FONT_DECLARE(font_mont_18);
LV_FONT_DECLARE(font_mont_24);
LV_FONT_DECLARE(font_mont_26);
LV_FONT_DECLARE(font_mont_64);
}

static const uint32_t COL_BG = 0x1A1A1A;
static const uint32_t COL_FG = 0xF0EEE6;
static const uint32_t COL_MUTED = 0x8A8780;
static const uint32_t COL_DIM = 0x5F5E5A;
static const uint32_t COL_TRACK = 0x333333;
static const uint32_t COL_OK = 0xD97757;  // Claude oranžna
static const uint32_t COL_WARN = 0xE8B04A;
static const uint32_t COL_CRIT = 0xE5534B;

static const uint32_t STALE_S = 600;         // starejše od 10 min -> "zastarelo"
static const int32_t WIN_5H_S = 5 * 3600;    // dolžina oken za črto tempa
static const int32_t WIN_7D_S = 7 * 86400;

static const int X0 = 12, BAR_W = 296;

struct Bar {
  lv_obj_t *bar, *tick;
  int y, h, tickPad;
};

static lv_obj_t *lblBig, *lblReset5, *lblPct7, *lblReset7, *lblStatus;
static lv_obj_t *pill, *pillLbl;
static Bar bar5, bar7;

static lv_obj_t *label(lv_obj_t *p, const lv_font_t *f, uint32_t col, int x, int y, const char *txt) {
  lv_obj_t *l = lv_label_create(p);
  lv_obj_set_style_text_font(l, f, 0);
  lv_obj_set_style_text_color(l, lv_color_hex(col), 0);
  lv_label_set_text(l, txt);
  lv_obj_set_pos(l, x, y);
  return l;
}

static lv_obj_t *label_right(lv_obj_t *p, const lv_font_t *f, uint32_t col, int yTop) {
  lv_obj_t *l = label(p, f, col, 0, 0, "");
  lv_obj_align(l, LV_ALIGN_TOP_RIGHT, -X0, yTop);
  return l;
}

static Bar make_bar(lv_obj_t *p, int y, int h, int tickPad) {
  Bar b{};
  b.y = y;
  b.h = h;
  b.tickPad = tickPad;
  b.bar = lv_bar_create(p);
  lv_obj_set_size(b.bar, BAR_W, h);
  lv_obj_set_pos(b.bar, X0, y);
  lv_bar_set_range(b.bar, 0, 100);
  for (lv_part_t part : {LV_PART_MAIN, LV_PART_INDICATOR}) {
    lv_obj_set_style_radius(b.bar, LV_RADIUS_CIRCLE, part);
    lv_obj_set_style_bg_opa(b.bar, LV_OPA_COVER, part);
  }
  lv_obj_set_style_pad_all(b.bar, 0, LV_PART_MAIN);
  lv_obj_set_style_bg_color(b.bar, lv_color_hex(COL_TRACK), LV_PART_MAIN);
  lv_obj_set_style_bg_color(b.bar, lv_color_hex(COL_OK), LV_PART_INDICATOR);

  // Črta tempa: kje bi bil ob enakomerni porabi skozi celo okno.
  b.tick = lv_obj_create(p);
  lv_obj_remove_style_all(b.tick);
  lv_obj_set_size(b.tick, 2, h + 2 * tickPad);
  lv_obj_set_style_bg_color(b.tick, lv_color_hex(COL_FG), 0);
  lv_obj_set_style_bg_opa(b.tick, LV_OPA_COVER, 0);
  lv_obj_add_flag(b.tick, LV_OBJ_FLAG_HIDDEN);
  return b;
}

static uint32_t level_color(float pct) { return pct >= 90 ? COL_CRIT : pct >= 70 ? COL_WARN : COL_OK; }

// Delež pretečenega okna 0..1, ali -1 če reset ni znan.
static float elapsed_frac(int32_t resetS, int32_t window) {
  if (resetS < 0) return -1;
  return std::clamp(1.0f - (float)resetS / (float)window, 0.0f, 1.0f);
}

static void set_bar(Bar &b, float pct, float frac) {
  const int v = pct < 0 ? 0 : (int)(pct + 0.5f);
  lv_bar_set_value(b.bar, v, LV_ANIM_ON);
  lv_obj_set_style_bg_color(b.bar, lv_color_hex(level_color(pct)), LV_PART_INDICATOR);
  if (frac < 0) {
    lv_obj_add_flag(b.tick, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_obj_set_pos(b.tick, X0 + (int)(frac * BAR_W) - 1, b.y - b.tickPad);
  lv_obj_remove_flag(b.tick, LV_OBJ_FLAG_HIDDEN);
}

static void fmt_duration(char *buf, size_t n, const char *prefix, int32_t s) {
  if (s < 0) { buf[0] = '\0'; return; }
  const int32_t d = s / 86400, h = (s % 86400) / 3600, m = (s % 3600) / 60;
  if (d > 0) snprintf(buf, n, "%s%ldd %ldh", prefix, (long)d, (long)h);
  else snprintf(buf, n, "%s%ldh %02ldm", prefix, (long)h, (long)m);
}

void ui_create() {
  lv_obj_t *scr = lv_screen_active();
  lv_obj_set_style_bg_color(scr, lv_color_hex(COL_BG), 0);
  lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
  lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

  // --- zgoraj: 5h ---
  label(scr, &font_mont_18, COL_MUTED, X0, 4, "SESSION 5h");

  pill = lv_obj_create(scr);
  lv_obj_remove_style_all(pill);
  lv_obj_set_size(pill, LV_SIZE_CONTENT, 22);
  lv_obj_set_style_radius(pill, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_border_width(pill, 1, 0);
  lv_obj_set_style_border_color(pill, lv_color_hex(COL_OK), 0);
  lv_obj_set_style_pad_hor(pill, 9, 0);
  lv_obj_align(pill, LV_ALIGN_TOP_RIGHT, -X0, 3);
  pillLbl = lv_label_create(pill);
  lv_obj_set_style_text_font(pillLbl, &font_mont_16, 0);
  lv_obj_set_style_text_color(pillLbl, lv_color_hex(COL_OK), 0);
  lv_obj_center(pillLbl);
  lv_obj_add_flag(pill, LV_OBJ_FLAG_HIDDEN);  // pokaže se le, če Pi pošlje "model"

  // velika številka levo, čas do reseta desno (poravnano na isto osnovnico)
  lblBig = label(scr, &font_mont_64, COL_FG, 9, 30, "--%");
  label(scr, &font_mont_18, COL_MUTED, 192, 30, "reset čez");
  lblReset5 = label(scr, &font_mont_26, COL_FG, 192, 50, "");
  bar5 = make_bar(scr, 86, 14, 4);  // bela črta = kje bi bil ob enakomerni porabi

  // --- spodaj: teden ---
  label(scr, &font_mont_18, COL_MUTED, X0, 112, "TEDEN");
  lblPct7 = label(scr, &font_mont_24, COL_FG, 84, 107, "--%");
  lblReset7 = label_right(scr, &font_mont_18, COL_MUTED, 112);
  bar7 = make_bar(scr, 138, 8, 3);

  lblStatus = label_right(scr, &font_mont_16, COL_DIM, 152);
  lv_label_set_text(lblStatus, "čakam na podatke ...");
}

static void set_status(const char *txt, uint32_t col) {
  lv_label_set_text(lblStatus, txt);
  lv_obj_set_style_text_color(lblStatus, lv_color_hex(col), 0);
}

void ui_update(const UsageData &d, bool wifiUp, int otaPct) {
  char buf[48];
  if (otaPct >= 0) {
    snprintf(buf, sizeof(buf), "posodabljam %d %%", otaPct);
    set_status(buf, COL_OK);
  }
  if (!d.valid) {
    if (otaPct < 0) set_status(wifiUp ? "čakam na podatke ..." : "povezujem WiFi ...", COL_DIM);
    return;
  }
  const int32_t elapsed = (int32_t)((now_ms() - d.rxMs) / 1000);

  // 5h
  const int32_t r5 = d.s5hResetS < 0 ? -1 : std::max<int32_t>(0, d.s5hResetS - elapsed);
  const float f5 = elapsed_frac(r5, WIN_5H_S);
  if (d.s5h < 0) snprintf(buf, sizeof(buf), "--%%");
  else snprintf(buf, sizeof(buf), "%d%%", (int)(d.s5h + 0.5f));
  lv_label_set_text(lblBig, buf);
  fmt_duration(buf, sizeof(buf), "", r5);
  lv_label_set_text(lblReset5, r5 < 0 ? "--" : buf);
  set_bar(bar5, d.s5h, f5);

  // teden
  const int32_t r7 = d.w7dResetS < 0 ? -1 : std::max<int32_t>(0, d.w7dResetS - elapsed);
  if (d.w7d < 0) snprintf(buf, sizeof(buf), "--%%");
  else snprintf(buf, sizeof(buf), "%d%%", (int)(d.w7d + 0.5f));
  lv_label_set_text(lblPct7, buf);
  fmt_duration(buf, sizeof(buf), "čez ", r7);
  lv_label_set_text(lblReset7, buf);
  set_bar(bar7, d.w7d, elapsed_frac(r7, WIN_7D_S));

  // model (opcijsko)
  if (d.model[0]) {
    lv_label_set_text(pillLbl, d.model);
    lv_obj_remove_flag(pill, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(pill, LV_OBJ_FLAG_HIDDEN);
  }

  if (otaPct >= 0) return;
  // starost podatkov in stanje WiFi
  const int32_t age = elapsed + (d.bridgeAgeS > 0 ? d.bridgeAgeS : 0);
  if (age > (int32_t)STALE_S) {
    snprintf(buf, sizeof(buf), "%sZASTARELO (%ld min)", wifiUp ? "" : "ni WiFi, ", (long)(age / 60));
    set_status(buf, COL_CRIT);
  } else {
    snprintf(buf, sizeof(buf), "%spred %ld s", wifiUp ? "" : "ni WiFi, ", (long)age);
    set_status(buf, COL_DIM);
  }
}
