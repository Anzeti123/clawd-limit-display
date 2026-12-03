# Fonti

Montserrat Regular (SIL OFL), generirano z lv_font_conv 1.5.3, 4 bpp, brez kompresije.

- 16, 18, 24, 26 px: ASCII + čšžČŠŽ
  `npx lv_font_conv --no-compress --format lvgl --bpp 4 --size 18 --font Montserrat-Regular.ttf -r 0x20-0x7E,0x10C-0x10D,0x160-0x161,0x17D-0x17E --lv-include lvgl.h --lv-font-name font_mont_18 -o font_mont_18.c`
- 64 px: samo `0123456789%-`
  `npx lv_font_conv --no-compress --format lvgl --bpp 4 --size 64 --font Montserrat-Regular.ttf --symbols "0123456789%-" --lv-include lvgl.h --lv-font-name font_mont_64 -o font_mont_64.c`
