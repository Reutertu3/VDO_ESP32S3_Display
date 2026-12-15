idf_component_register(
    SRCS "main.c" "display.c" "dashboard.c" "serialdata.c" "touch.c" "infomenu.c" "calib.c"
         "ui/ui_font_din_20.c" "ui/ui_font_din_24.c"
         "ui/ui_font_futura_heavy_18.c" "ui/ui_font_futura_heavy_26.c"
         "ui/ui_font_organetto_expb_old_28.c"
         "ui/ui_image_icon_bat_alpha.c" "ui/ui_image_icon_oil_alpha.c" "ui/ui_image_icon_water_alpha.c"
    INCLUDE_DIRS "." "ui"
    REQUIRES esp_lcd esp_driver_gpio esp_driver_uart esp_driver_i2c esp_timer esp_app_format nvs_flash
)
