/*
 * Information menu.
 *
 * Touch and hold a dashboard screen for 1 s (TOUCH_LONG_PRESS_MS) to open the menu.
 * The menu shows the firmware, the display, the memory and the vehicle data link.
 * While the menu is open, the dashboard is stopped: the needles and the GPS spinner do not move.
 * Thus LVGL draws only the menu. Push "Close" to go back.
 */
#include "infomenu.h"

#include <stdio.h>

#include "config.h"
#include "dashboard.h"
#include "display.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "fonts.h"
#include "lvgl.h"
#include "serialdata.h"

static const char *TAG = "infomenu";

#define REFRESH_MS       500
#define LINK_TIMEOUT_US  (2 * 1000 * 1000)   /* No accepted line for this time: "no data". */

#define COLOR_PANEL      lv_color_hex(0x292929)
#define COLOR_TEXT       lv_color_hex(0xeeeeee)
#define COLOR_KEY        lv_color_hex(0x9a9a9a)
#define COLOR_ACCENT     lv_color_hex(0xff6700)
#define COLOR_BUTTON_TEXT lv_color_hex(0x131313)

static lv_obj_t *s_panel;
static lv_obj_t *s_values;
static lv_timer_t *s_timer;

static const char KEYS[] =
    "Firmware\n"
    "ESP-IDF\n"
    "Display\n"
    "PSRAM\n"
    "Free memory\n"
    "Uptime\n"
    "Lost panel frames\n"
    "Vehicle data\n"
    "Lines\n"
    "Speed, GPS\n"
    "Coolant, oil\n"
    "Battery";

static void format_link(char *buf, size_t size, const serialdata_stats_t *st, int64_t now_us)
{
    if (st->demo) {
        snprintf(buf, size, "Demo mode (SERIAL_DEMO_MODE 1)");
    } else if (st->last_accepted_us == 0) {
        snprintf(buf, size, "No data received (UART%d, IO%d)", SERIAL_UART_NUM, SERIAL_PIN_RX);
    } else if (now_us - st->last_accepted_us > LINK_TIMEOUT_US) {
        snprintf(buf, size, "No data for %lld s", (now_us - st->last_accepted_us) / 1000000);
    } else {
        snprintf(buf, size, "Connected, last line %lld ms ago", (now_us - st->last_accepted_us) / 1000);
    }
}

static void refresh(lv_timer_t *timer)
{
    const esp_app_desc_t *app = esp_app_get_description();
    int64_t now_us = esp_timer_get_time();
    uint32_t up_s = (uint32_t)(now_us / 1000000);
    serialdata_stats_t st;
    serialdata_get_stats(&st);
    vehicle_data_t data;
    serialdata_get(&data);
    char link[64];
    format_link(link, sizeof(link), &st, now_us);

    static char text[640];
    snprintf(text, sizeof(text),
             "%s (%s %s)\n"
             "%s\n"
             "%d x %d, PCLK %d MHz, %.1f Hz\n"
             "%d MHz\n"
             "internal %u KB, PSRAM %u KB\n"
             "%lu:%02lu:%02lu\n"
             "%lu\n"
             "%s\n"
             "%lu accepted, %lu rejected\n"
             "%.1f km/h, %s\n"
             "%.1f °C, %.1f °C\n"
             "%.1f V",
             app->version, app->date, app->time,
             app->idf_ver,
             LCD_H_RES, LCD_V_RES, LCD_PIXEL_CLOCK_HZ / 1000000, 1e6 / LCD_FRAME_US,
             CONFIG_SPIRAM_SPEED,
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024),
             (unsigned long)(up_s / 3600), (unsigned long)(up_s / 60 % 60), (unsigned long)(up_s % 60),
             (unsigned long)display_lost_frames(),
             link,
             (unsigned long)st.lines_accepted, (unsigned long)st.lines_rejected,
             data.speed_kmh, data.gps_fix ? "fix" : "no fix",
             data.water_temp_c, data.oil_temp_c,
             data.battery_v);
    lv_label_set_text_static(s_values, text);
}

static void on_close(lv_event_t *e)
{
    lv_timer_del(s_timer);
    lv_obj_del_async(s_panel);   /* The button of this event is a child of the panel. */
    s_panel = NULL;
    dashboard_set_paused(false);
    ESP_LOGD(TAG, "Closed");
}

static lv_obj_t *create_text(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_color_t color, const lv_font_t *font)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_pos(label, x, y);
    lv_obj_set_style_text_color(label, color, LV_PART_MAIN);
    lv_obj_set_style_text_font(label, font, LV_PART_MAIN);
    lv_obj_set_style_text_line_space(label, 6, LV_PART_MAIN);
    return label;
}

void infomenu_open(void)
{
    if (s_panel != NULL) {
        return;
    }
    ESP_LOGD(TAG, "Opened");
    dashboard_set_paused(true);

    /* An opaque panel on the top layer. It covers the screen and takes all touches. */
    s_panel = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(s_panel);
    lv_obj_set_size(s_panel, LCD_H_RES, LCD_V_RES);
    lv_obj_set_style_bg_color(s_panel, COLOR_PANEL, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_panel, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_add_flag(s_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(s_panel, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = create_text(s_panel, 30, 22, COLOR_ACCENT, &ui_font_futura_heavy_26);
    lv_label_set_text_static(title, "Information");

    lv_obj_t *keys = create_text(s_panel, 30, 74, COLOR_KEY, &lv_font_montserrat_22);
    lv_label_set_text_static(keys, KEYS);
    s_values = create_text(s_panel, 250, 74, COLOR_TEXT, &lv_font_montserrat_22);

    lv_obj_t *btn = lv_btn_create(s_panel);
    lv_obj_set_pos(btn, 660, 400);
    lv_obj_set_size(btn, 110, 60);
    lv_obj_set_style_bg_color(btn, COLOR_ACCENT, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(btn, COLOR_TEXT, LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_add_event_cb(btn, on_close, LV_EVENT_CLICKED, NULL);
    lv_obj_t *label = lv_label_create(btn);
    lv_label_set_text_static(label, "Close");
    lv_obj_center(label);
    lv_obj_set_style_text_font(label, &ui_font_futura_heavy_18, LV_PART_MAIN);
    lv_obj_set_style_text_color(label, COLOR_BUTTON_TEXT, LV_PART_MAIN);

    refresh(NULL);
    s_timer = lv_timer_create(refresh, REFRESH_MS, NULL);
}

static void on_long_press(lv_event_t *e)
{
    infomenu_open();
}

void infomenu_init(void)
{
    dashboard_on_long_press(on_long_press);
}
