/*
 * Menu with two pages: "Information" and "Colour".
 *
 * Touch and hold a dashboard screen for 1 s (TOUCH_LONG_PRESS_MS) to open the menu.
 * - Information: the firmware, the display, the memory and the vehicle data link.
 * - Colour: the colour calibration of the panel (calib.h). The panel shows each change at once.
 *   "Close" saves the calibration.
 * While the menu is open, the dashboard is stopped: the needles and the GPS spinner do not move.
 * Thus LVGL draws only the menu. Push "Close" to go back.
 */
#include "infomenu.h"

#include <stdio.h>
#include <string.h>

#include "calib.h"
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
#define COLOR_RAISED     lv_color_hex(0x4a4a4a)

static lv_obj_t *s_panel;
static lv_obj_t *s_title;
static lv_obj_t *s_page_info;
static lv_obj_t *s_page_colour;
static lv_obj_t *s_tab_info;
static lv_obj_t *s_tab_colour;
static lv_obj_t *s_values;
static lv_obj_t *s_calib_label[CALIB_COUNT];
static lv_obj_t *s_calib_slider[CALIB_COUNT];
static lv_timer_t *s_timer;
static calib_t s_calib_at_open;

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
    if (lv_obj_has_flag(s_page_info, LV_OBJ_FLAG_HIDDEN)) {
        return;
    }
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

static lv_obj_t *create_text(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_color_t color, const lv_font_t *font)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_pos(label, x, y);
    lv_obj_set_style_text_color(label, color, LV_PART_MAIN);
    lv_obj_set_style_text_font(label, font, LV_PART_MAIN);
    lv_obj_set_style_text_line_space(label, 2, LV_PART_MAIN);
    return label;
}

static lv_obj_t *create_button(lv_obj_t *parent, lv_coord_t x, lv_coord_t w, const char *text, lv_event_cb_t cb)
{
    lv_obj_t *btn = lv_btn_create(parent);
    lv_obj_set_pos(btn, x, 400);
    lv_obj_set_size(btn, w, 60);
    lv_obj_set_style_bg_color(btn, COLOR_ACCENT, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(btn, COLOR_TEXT, LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *label = lv_label_create(btn);
    lv_label_set_text_static(label, text);
    lv_obj_center(label);
    lv_obj_set_style_text_font(label, &ui_font_futura_heavy_18, LV_PART_MAIN);
    lv_obj_set_style_text_color(label, COLOR_BUTTON_TEXT, LV_PART_MAIN);
    return btn;
}

/* A page fills the panel between the title and the buttons. */
static lv_obj_t *create_page(void)
{
    lv_obj_t *page = lv_obj_create(s_panel);
    lv_obj_remove_style_all(page);
    lv_obj_set_pos(page, 0, 74);
    lv_obj_set_size(page, LCD_H_RES, 316);
    lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return page;
}

/* ---------------------------------------------------------------------------
 * Colour page.
 * ------------------------------------------------------------------------- */

static void update_calib_labels(const calib_t *c)
{
    const uint8_t *v = &c->saturation;
    for (int i = 0; i < CALIB_COUNT; i++) {
        lv_label_set_text_fmt(s_calib_label[i], "%s  %u %%", calib_names[i], v[i]);
    }
}

static void on_calib_slider(lv_event_t *e)
{
    calib_t c = calib_get();
    uint8_t *v = &c.saturation;
    for (int i = 0; i < CALIB_COUNT; i++) {
        v[i] = (uint8_t)lv_slider_get_value(s_calib_slider[i]);
    }
    update_calib_labels(&c);
    calib_apply(&c);
}

static void on_calib_reset(lv_event_t *e)
{
    calib_t c = CALIB_NEUTRAL;
    for (int i = 0; i < CALIB_COUNT; i++) {
        lv_slider_set_value(s_calib_slider[i], 100, LV_ANIM_OFF);
    }
    update_calib_labels(&c);
    calib_apply(&c);
}

static void add_swatch(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h, uint32_t rgb)
{
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_set_pos(box, x, y);
    lv_obj_set_size(box, w, h);
    lv_obj_set_style_bg_color(box, lv_color_hex(rgb), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, LV_PART_MAIN);
}

static void build_colour_page(lv_obj_t *page)
{
    calib_t c = calib_get();
    const uint8_t *v = &c.saturation;
    for (int i = 0; i < CALIB_COUNT; i++) {
        s_calib_label[i] = create_text(page, 30, i * 52, COLOR_KEY, &lv_font_montserrat_22);
        lv_obj_t *sl = s_calib_slider[i] = lv_slider_create(page);
        lv_obj_set_pos(sl, 40, i * 52 + 30);
        lv_obj_set_size(sl, 360, 12);
        lv_slider_set_range(sl, calib_min[i], calib_max[i]);
        lv_slider_set_value(sl, v[i], LV_ANIM_OFF);
        lv_obj_set_style_bg_color(sl, COLOR_RAISED, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(sl, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_bg_color(sl, COLOR_ACCENT, LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(sl, COLOR_TEXT, LV_PART_KNOB);
        /* A larger touch area: the slider is thin. */
        lv_obj_set_ext_click_area(sl, 14);
        lv_obj_add_event_cb(sl, on_calib_slider, LV_EVENT_VALUE_CHANGED, NULL);
    }
    update_calib_labels(&c);

    /* Test picture. Grey must stay grey from black to white. */
    lv_obj_t *hint = create_text(page, 450, 0, COLOR_KEY, &lv_font_montserrat_22);
    lv_label_set_text_static(hint, "Test picture");
    for (int i = 0; i < 16; i++) {
        uint32_t g = (uint32_t)(i * 255 / 15);
        add_swatch(page, 450 + i * 20, 36, 20, 60, g << 16 | g << 8 | g);
    }
    static const uint32_t COLOURS[] = { 0xff0000, 0x00ff00, 0x0000ff, 0x00ffff, 0xff00ff, 0xffff00, 0xffffff, 0x000000 };
    for (int i = 0; i < 8; i++) {
        add_swatch(page, 450 + i * 40, 110, 40, 60, COLOURS[i]);
    }
    /* The colours of the dashboard: dial, text and accent. The panel background is the screen colour. */
    static const uint32_t DASH[] = { 0x363636, 0xeeeeee, 0xff6700 };
    for (int i = 0; i < 3; i++) {
        add_swatch(page, 450 + i * 107, 184, 106, 60, DASH[i]);
    }
    lv_obj_set_y(create_button(page, 450, 140, "Reset", on_calib_reset), 256);
}

/* ---------------------------------------------------------------------------
 * Menu.
 * ------------------------------------------------------------------------- */

static void show_page(bool colour)
{
    if (colour) {
        lv_obj_add_flag(s_page_info, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(s_page_colour, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_page_colour, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(s_page_info, LV_OBJ_FLAG_HIDDEN);
    }
    lv_label_set_text_static(s_title, colour ? "Colour" : "Information");
    lv_obj_t *active = colour ? s_tab_colour : s_tab_info;
    lv_obj_t *inactive = colour ? s_tab_info : s_tab_colour;
    lv_obj_set_style_bg_color(active, COLOR_ACCENT, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(lv_obj_get_child(active, 0), COLOR_BUTTON_TEXT, LV_PART_MAIN);
    lv_obj_set_style_bg_color(inactive, COLOR_RAISED, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(lv_obj_get_child(inactive, 0), COLOR_TEXT, LV_PART_MAIN);
    refresh(NULL);
}

static void on_tab_info(lv_event_t *e)
{
    show_page(false);
}

static void on_tab_colour(lv_event_t *e)
{
    show_page(true);
}

static void on_close(lv_event_t *e)
{
    calib_t c = calib_get();
    if (memcmp(&c, &s_calib_at_open, sizeof(c)) != 0) {
        calib_save();
    }
    lv_timer_del(s_timer);
    lv_obj_del_async(s_panel);   /* The button of this event is a child of the panel. */
    s_panel = NULL;
    dashboard_set_paused(false);
    ESP_LOGD(TAG, "Closed");
}

void infomenu_open(void)
{
    if (s_panel != NULL) {
        return;
    }
    ESP_LOGD(TAG, "Opened");
    dashboard_set_paused(true);
    s_calib_at_open = calib_get();

    /* An opaque panel on the top layer. It covers the screen and takes all touches. */
    s_panel = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(s_panel);
    lv_obj_set_size(s_panel, LCD_H_RES, LCD_V_RES);
    lv_obj_set_style_bg_color(s_panel, COLOR_PANEL, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_panel, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_add_flag(s_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(s_panel, LV_OBJ_FLAG_SCROLLABLE);

    s_title = create_text(s_panel, 30, 22, COLOR_ACCENT, &ui_font_futura_heavy_26);

    s_page_info = create_page();
    lv_obj_t *keys = create_text(s_page_info, 30, 0, COLOR_KEY, &lv_font_montserrat_22);
    lv_label_set_text_static(keys, KEYS);
    s_values = create_text(s_page_info, 250, 0, COLOR_TEXT, &lv_font_montserrat_22);

    s_page_colour = create_page();
    build_colour_page(s_page_colour);

    s_tab_info = create_button(s_panel, 30, 140, "Information", on_tab_info);
    s_tab_colour = create_button(s_panel, 190, 140, "Colour", on_tab_colour);
    create_button(s_panel, 660, 110, "Close", on_close);

    show_page(false);
    s_timer = lv_timer_create(refresh, REFRESH_MS, NULL);
}

void infomenu_show_colour(void)
{
    show_page(true);
}

static void on_long_press(lv_event_t *e)
{
    infomenu_open();
}

void infomenu_init(void)
{
    dashboard_on_long_press(on_long_press);
}
