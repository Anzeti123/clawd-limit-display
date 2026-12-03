idf_component_register(
    SRCS
        "main.cpp"
        "display/display.cpp"
        "link/serial_link.cpp"
        "ui/ui.cpp"
        "ui/fonts/font_mont_10.c"
        "ui/fonts/font_mont_12.c"
        "ui/fonts/font_mont_14.c"
        "ui/fonts/font_mont_50.c"
    INCLUDE_DIRS "."
    REQUIRES
        esp_lcd
        esp_driver_spi
        esp_driver_ledc
        esp_driver_usb_serial_jtag
        esp_timer
)
