#pragma once
// ESP32-C3 Super Mini -> ST7789 1.9" 170x320 (8-pinski modul)
// GPIO6/7/10 so namenski FSPI pini (najhitrejši SPI).
// NE uporabljaj: GPIO2, 8, 9 (strapping; 8 = LED, 9 = BOOT), 20/21 (UART0), 18/19 (USB).

#define PIN_TFT_SCLK 6   // SCL
#define PIN_TFT_MOSI 7   // SDA
#define PIN_TFT_CS   10  // CS
#define PIN_TFT_DC   5   // DC
#define PIN_TFT_RST  4   // RES
#define PIN_TFT_BL   3   // BLK (PWM)

// Zaslon ležeče (landscape): 320 x 170
#define TFT_WIDTH  320
#define TFT_HEIGHT 170

// ST7789 ima 240 stolpcev, panel 170 px je centriran: (240 - 170) / 2 = 35.
// Če je slika zamaknjena ali negativna, popravi tukaj.
#define TFT_GAP_X       0
#define TFT_GAP_Y       35
#define TFT_INVERT      1
#define TFT_MIRROR_X    1
#define TFT_MIRROR_Y    0
#define TFT_SPI_HZ      (40 * 1000 * 1000)
