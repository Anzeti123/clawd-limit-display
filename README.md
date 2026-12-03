# Claude limit display (ESP-IDF)

Figura z zaslonom 1.9" ST7789 (170×320), ki prikazuje porabo Claude limitov
(5h session in tedenski). ESP32-C3 Super Mini bere podatke **prek WiFi** z
bridge-a na Raspberry Pi; posodobitve firmware gredo **OTA prek WiFi**.

```
Anthropic usage API ──> Pi: tools/pi-bridge (HTTP :8080) <──WiFi── ESP32-C3 ──SPI──> ST7789
                                                                   (LVGL 9, OTA :80)
```

USB na ESP ostane samo za napajanje (in kot rezervni podatkovni kanal, glej spodaj).

## Okolje

- ESP-IDF **v5.5.3** (`C:\esp\v5.5.3\esp-idf`), VS Code razširitev *ESP-IDF*
- Komponente (`main/idf_component.yml`): `lvgl/lvgl` 9.x, `espressif/esp_lvgl_port`, `espressif/mdns`
- Nastavitve: `sdkconfig.defaults` + lokalni `sdkconfig.secrets`; kasneje `idf.py menuconfig` → *Clawd display*

## Prva namestitev

1. `copy sdkconfig.secrets.example sdkconfig.secrets` in vpiši WiFi SSID, geslo in poljuben OTA žeton.
   Datoteka ni v gitu. Upošteva se, ko se `sdkconfig` ustvari na novo (če ga že imaš, ga premakni stran).
2. `idf.py build`
3. **Prvič po USB** (nova tabela particij): `idf.py -p COMx flash` ali prek Pi-ja z esptool (`@build/flash_args`).
4. Na Pi-ju: `tools/pi-bridge` kot systemd service (HTTP na portu 8080, samo lokalno omrežje).

## Posodobitve (OTA)

```powershell
idf.py build
.\tools\ota.ps1                 # -> http://clawd-display.local/ota
.\tools\ota.ps1 -Target 192.168.1.50
```

`GET http://clawd-display.local/` vrne verzijo, particijo, RSSI in starost podatkov.
Nova verzija se potrdi šele, ko pride na WiFi (v 90 s); sicer bootloader vrne prejšnjo (rollback).
Brez nastavljenega `CLAWD_OTA_TOKEN` OTA ne sprejme ničesar.

## Struktura

| Pot | Kaj je |
|---|---|
| `CMakeLists.txt`, `sdkconfig.defaults`, `partitions.csv` | projekt, nastavitve, 2× OTA particija (1.875 MB) |
| `main/Kconfig.projbuild` | WiFi, URL bridge-a, interval, OTA žeton, moč oddajanja |
| `main/main.cpp` | zaslon → UI → USB link → WiFi → OTA strežnik → HTTP link → zanka |
| `main/config/pins.h` | pini, odmik zaslona, invert, zrcaljenje |
| `main/display/` | SPI + `esp_lcd` ST7789 + osvetlitev (LEDC) + `esp_lvgl_port` |
| `main/net/wifi.*` | WiFi STA, ponovno povezovanje, mDNS `clawd-display.local` |
| `main/link/http_link.*` | periodično `GET` z bridge-a (`.local` prek mDNS) |
| `main/link/serial_link.*` | rezervni kanal: JSON vrstice po USB (`usb_serial_jtag`) |
| `main/ota/` | HTTP strežnik: `/` stanje, `/ota` posodobitev, potrditev/rollback |
| `main/model/usage.*` | podatki, razčlenjevanje JSON, skupna shramba |
| `main/ui/` | LVGL zaslon in fonti (Montserrat + čšž) |
| `tools/pi-bridge/` | bridge za Pi + systemd service + udev pravilo |
| `tools/ota.ps1`, `tools/ota.sh` | nalaganje firmware prek WiFi |

LVGL teče v lastnem tasku (esp_lvgl_port). Klice LVGL iz drugih taskov ovij z
`lvgl_port_lock()` / `lvgl_port_unlock()`.

## ESP32-C3 Super Mini in WiFi

Veliko teh ploščic se pri polni moči oddajanja ne poveže (slaba antena/regulator).
Privzeto je omejeno na 8.5 dBm (`CLAWD_WIFI_TX_POWER=34`). Če je signal v figuri prešibek,
poskusi 40–52, ne pa polne moči.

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

## Protokol (bridge → ESP)

HTTP `GET /usage` na bridge-u ali ena vrstica po USB, zaključena z `\n`:

```json
{"s5h":34,"s5h_reset_s":8100,"w7d":12,"w7d_reset_s":259200,"age_s":40}
```

Po USB ESP odgovori `ok` ali `err` (port odpiraj z `dtr=False, rts=False`, sicer se ESP resetira).

Če je slika zamaknjena/zrcaljena/negativna: `main/config/pins.h`. Če so barve napačne: `main/display/display.cpp`, `swap_bytes`.

## CAD / tisk (`cad/`)

- `cad/print/` – datoteke za tisk (v3): `telo`, `pokrov`, `ocala` (z vzorcem), `ocala_ravna`, `napis`. `Clawd_Mini_v3_telo_glava_dol.3mf` je telo, obrnjeno z glavo navzdol (tako se tiska).
- `cad/source/build_v3.py` – skripta (trimesh + manifold3d), ki iz izvornega modela `obj_1_Cube.stl` zgradi telo z odprtino za zaslon, zadnji prostor, pokrov in kanal za kabel.
- Vijaki: zaslon 4x samorezni M2x5 (ne daljši), pokrov 4x M2x6/M2x8, glava max Ø4 mm.
