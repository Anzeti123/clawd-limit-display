# Claude limit display (ESP-IDF)

Figura z zaslonom 1.9" ST7789 (170×320), ki prikazuje porabo Claude limitov
(5h session in tedenski). ESP32-C3 Super Mini dobi podatke po USB kablu od Raspberry Pi.

```
Pi: tools/pi-bridge  ──USB (serial/JTAG), 1 vrstica JSON──>  ESP32-C3  ──SPI──>  ST7789
    (OAuth usage endpoint)                                   (esp_lcd + LVGL 9)
```

## Okolje

- ESP-IDF **v5.5.3** (`C:\esp\v5.5.3\esp-idf`), VS Code razširitev *ESP-IDF*
- Komponente prek Component Managerja (`main/idf_component.yml`): `lvgl/lvgl` 9.x, `espressif/esp_lvgl_port`
- Nastavitve: `sdkconfig.defaults` (cilj, konzola na USB, LVGL fonti); spreminjaj z `idf.py menuconfig`

## Struktura

| Pot | Kaj je |
|---|---|
| `CMakeLists.txt`, `sdkconfig.defaults` | projekt in privzete nastavitve |
| `main/idf_component.yml` | odvisnosti (LVGL, esp_lvgl_port) |
| `main/main.cpp` | `app_main`: zaslon → UI → serijska povezava → zanka osveževanja |
| `main/config/pins.h` | pini, odmik zaslona, invert, zrcaljenje |
| `main/display/` | SPI + `esp_lcd` ST7789 + osvetlitev (LEDC) + `esp_lvgl_port` |
| `main/link/` | task, ki bere JSON vrstice z `usb_serial_jtag` |
| `main/model/usage.h` | podatki, ki jih delita link in UI |
| `main/ui/` | LVGL zasloni |
| `tools/pi-bridge/` | Python most za Pi (zdaj HTTP; dodati je treba serijski izhod) |

LVGL teče v lastnem tasku (esp_lvgl_port). Klice LVGL iz drugih taskov ovij z
`lvgl_port_lock()` / `lvgl_port_unlock()`.

## Vezava (C3 Super Mini → zaslon)

| Zaslon | C3 |
|---|---|
| GND | GND |
| VCC | 5V |
| SCL | GPIO6 |
| SDA | GPIO7 |
| CS | GPIO10 |
| DC | GPIO5 |
| RES | GPIO4 |
| BLK | GPIO3 |

## Protokol Pi → ESP

Ena vrstica JSON, zaključena z `\n`:

```json
{"s5h":34,"s5h_reset_s":8100,"w7d":12,"w7d_reset_s":259200,"age_s":40}
```

ESP odgovori `ok` ali `err`. Ob odpiranju porta na Pi-ju nastavi `dtr=False, rts=False`.

## Gradnja in nalaganje

VS Code (ESP-IDF): *Set Espressif Device Target* → esp32c3, nato **Build**, **Flash**, **Monitor**.
Ukazna vrstica (ESP-IDF PowerShell): `idf.py build flash monitor`

Test brez Pi-ja: v monitorju pošlji zgornjo JSON vrstico.

Če je slika zamaknjena/zrcaljena/negativna: `main/config/pins.h` (`TFT_GAP_*`, `TFT_MIRROR_*`, `TFT_INVERT`).
Če so barve napačne: `main/display/display.cpp`, `dc.flags.swap_bytes`.

## CAD / tisk (`cad/`)

- `cad/print/` – datoteke za tisk (v3): `telo`, `pokrov`, `ocala` (z vzorcem), `ocala_ravna`, `napis`. `Clawd_Mini_v3_telo_glava_dol.3mf` je telo, obrnjeno z glavo navzdol (tako se tiska).
- `cad/source/build_v3.py` – skripta (trimesh + manifold3d), ki iz izvornega modela `obj_1_Cube.stl` zgradi telo z odprtino za zaslon, zadnji prostor, pokrov in kanal za kabel.
- Vijaki: zaslon 4x samorezni M2x5 (ne daljši), pokrov 4x M2x6/M2x8, glava max Ø4 mm.
