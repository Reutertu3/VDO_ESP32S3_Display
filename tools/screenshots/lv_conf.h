/* LVGL configuration for the PC screenshot tool. Same values as sdkconfig.defaults. */
#ifndef LV_CONF_H
#define LV_CONF_H

#define LV_COLOR_DEPTH                   16
#define LV_COLOR_16_SWAP                 0
#define LV_MEM_CUSTOM                    1
#define LV_DPI_DEF                       130
#define LV_FONT_MONTSERRAT_14            1
#define LV_FONT_MONTSERRAT_22            1
#define LV_FONT_MONTSERRAT_26            1
#define LV_FONT_DEFAULT                  &lv_font_montserrat_26
#define LV_USE_SNAPSHOT                  1
#define LV_USE_METER                     1
#define LV_USE_SPINNER                   1
#define LV_USE_THEME_DEFAULT             1
#define LV_THEME_DEFAULT_GROW            1
#define LV_THEME_DEFAULT_TRANSITION_TIME 80

#endif /* LV_CONF_H */
