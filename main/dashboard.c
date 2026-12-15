/*
 * Dashboard UI.
 *
 * Performance method:
 * 1. At start, the system makes each screen with the original LVGL widgets (meters, labels,
 *    icons). These widgets have no needles.
 * 2. The system draws that screen one time into an image in PSRAM ("static layer").
 *    Then it deletes the widgets.
 * 3. During operation, each screen has only: the static layer image, the needles (lines),
 *    the needle pivots, the buttons and the GPS status.
 *
 * When a needle moves, LVGL redraws only the small area around the old and the new needle.
 * To redraw the background, LVGL copies pixels from the static layer image. This copy is fast.
 * LVGL does not draw the ticks, the labels or the scaled icons again.
 */
#include "dashboard.h"

#include <math.h>

#include "config.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "fonts.h"
#include "images.h"
#include "lvgl.h"
#include "serialdata.h"

static const char *TAG = "dashboard";

#define COLOR_SCREEN      lv_color_hex(0x292929)
#define COLOR_DIAL        lv_color_hex(0x363636)
#define COLOR_DIAL_TEXT   lv_color_hex(0xf6f6f6)
#define COLOR_TICK        lv_color_hex(0xfafafa)
#define COLOR_TICK_MAJOR  lv_color_hex(0xeeeeee)
#define COLOR_TEXT        lv_color_hex(0xeeeeee)
#define COLOR_ACCENT      lv_color_hex(0xff6700)
#define COLOR_BUTTON_TEXT lv_color_hex(0x131313)

#define DEG_TO_RAD        (3.14159265f / 180.0f)

/* Static look of one round gauge. The values are the same as in the EEZ Studio project. */
typedef struct {
    lv_coord_t x, y, size;
    int32_t min, max;
    uint16_t angle_range, rotation;
    uint16_t tick_count, tick_width, tick_length;
    uint16_t major_nth, major_width, major_length;
    int16_t label_gap;
    const lv_font_t *font;
    uint16_t needle_width;
} gauge_spec_t;

/* One moving needle. All coordinates are screen coordinates. */
typedef struct {
    const float *source;      /* Value in the vehicle data that the needle shows. */
    float min, max;
    float angle_start_deg, angle_range_deg;
    float center_x, center_y, length;
    float shown;              /* Filtered value that the needle shows now. */
    lv_point_t points[2];     /* Line points, relative to the line object. */
    lv_point_t tip;           /* Tip position of the last drawn frame. */
    lv_obj_t *line;
} needle_t;

enum { NEEDLE_SPEED, NEEDLE_OIL, NEEDLE_WATER, NEEDLE_BATTERY, NEEDLE_COUNT };

static needle_t s_needles[NEEDLE_COUNT];
static vehicle_data_t s_data;
static lv_obj_t *s_screen_main;
static lv_obj_t *s_screen_secondary;
static lv_obj_t *s_gps_spinner;
static lv_obj_t *s_gps_label;
static bool s_paused;

static const gauge_spec_t SPEEDOMETER = {
    .x = 30, .y = 4, .size = 472, .min = 0, .max = 110, .angle_range = 270, .rotation = 135,
    .tick_count = 111, .tick_width = 2, .tick_length = 15,
    .major_nth = 10, .major_width = 5, .major_length = 20, .label_gap = 26,
    .font = &lv_font_montserrat_26, .needle_width = 8,
};
static const gauge_spec_t OIL_GAUGE = {
    .x = 540, .y = 120, .size = 240, .min = 40, .max = 140, .angle_range = 210, .rotation = 165,
    .tick_count = 41, .tick_width = 1, .tick_length = 5,
    .major_nth = 8, .major_width = 3, .major_length = 12, .label_gap = 18,
    .font = &ui_font_din_24, .needle_width = 5,
};
static const gauge_spec_t WATER_GAUGE = {
    .x = 20, .y = 120, .size = 240, .min = 40, .max = 140, .angle_range = 210, .rotation = 165,
    .tick_count = 41, .tick_width = 1, .tick_length = 5,
    .major_nth = 8, .major_width = 3, .major_length = 12, .label_gap = 18,
    .font = &ui_font_din_24, .needle_width = 5,
};
static const gauge_spec_t BATTERY_GAUGE = {
    .x = 300, .y = 140, .size = 200, .min = 8, .max = 16, .angle_range = 210, .rotation = 165,
    .tick_count = 21, .tick_width = 1, .tick_length = 5,
    .major_nth = 5, .major_width = 3, .major_length = 12, .label_gap = 17,
    .font = &ui_font_din_24, .needle_width = 5,
};

/* ---------------------------------------------------------------------------
 * Static layer.
 * ------------------------------------------------------------------------- */

/* Make a meter with a scale but with no needle. The meter becomes part of the static layer. */
static lv_obj_t *create_dial(lv_obj_t *parent, const gauge_spec_t *spec)
{
    lv_obj_t *meter = lv_meter_create(parent);
    lv_obj_set_pos(meter, spec->x, spec->y);
    lv_obj_set_size(meter, spec->size, spec->size);
    lv_meter_scale_t *scale = lv_meter_add_scale(meter);
    lv_meter_set_scale_ticks(meter, scale, spec->tick_count, spec->tick_width, spec->tick_length, COLOR_TICK);
    lv_meter_set_scale_major_ticks(meter, scale, spec->major_nth, spec->major_width, spec->major_length,
                                   COLOR_TICK_MAJOR, spec->label_gap);
    lv_meter_set_scale_range(meter, scale, spec->min, spec->max, spec->angle_range, spec->rotation);
    lv_obj_set_style_bg_color(meter, COLOR_DIAL, LV_PART_MAIN);
    lv_obj_set_style_text_color(meter, COLOR_DIAL_TEXT, LV_PART_MAIN);
    lv_obj_set_style_text_font(meter, spec->font, LV_PART_MAIN);
    lv_obj_set_style_text_letter_space(meter, 0, LV_PART_MAIN);
    return meter;
}

static void create_label(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, const char *text, const lv_font_t *font)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_pos(label, x, y);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, font, LV_PART_MAIN);
    lv_obj_set_style_text_color(label, COLOR_TEXT, LV_PART_MAIN);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
}

static void create_icon(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, const lv_img_dsc_t *src, uint16_t zoom)
{
    lv_obj_t *img = lv_img_create(parent);
    lv_obj_set_pos(img, x, y);
    lv_img_set_src(img, src);
    lv_img_set_zoom(img, zoom);
}

/* Read the needle geometry from the meter. lv_meter uses the same calculation for its needles. */
static void init_needle(needle_t *needle, lv_obj_t *meter, const gauge_spec_t *spec, const float *source)
{
    lv_area_t content;
    lv_obj_update_layout(meter);
    lv_obj_get_content_coords(meter, &content);
    lv_coord_t r_edge = lv_area_get_width(&content) / 2;

    needle->source = source;
    needle->min = (float)spec->min;
    needle->max = (float)spec->max;
    needle->angle_start_deg = (float)spec->rotation;
    needle->angle_range_deg = (float)spec->angle_range;
    needle->center_x = (float)(content.x1 + r_edge);
    needle->center_y = (float)(content.y1 + r_edge);
    needle->length = (float)(r_edge - 5);
    needle->shown = needle->min;
    needle->tip.x = LV_COORD_MIN;
}

/* Make the needle line and the pivot. Call this after the static layer is complete. */
static void create_needle_objects(needle_t *needle, lv_obj_t *screen, const gauge_spec_t *spec,
                                  lv_coord_t pivot_size, lv_color_t pivot_color)
{
    lv_obj_t *line = lv_line_create(screen);
    lv_obj_remove_style_all(line);
    lv_obj_set_style_line_width(line, spec->needle_width, LV_PART_MAIN);
    lv_obj_set_style_line_color(line, COLOR_ACCENT, LV_PART_MAIN);
    lv_obj_set_style_line_rounded(line, false, LV_PART_MAIN);
    needle->line = line;

    /* lv_meter draws the pivot from (center - size/2) to (center + size/2), both included. */
    lv_obj_t *pivot = lv_obj_create(screen);
    lv_obj_remove_style_all(pivot);
    lv_obj_set_size(pivot, pivot_size + 1, pivot_size + 1);
    lv_obj_set_pos(pivot, (lv_coord_t)needle->center_x - pivot_size / 2, (lv_coord_t)needle->center_y - pivot_size / 2);
    lv_obj_set_style_radius(pivot, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(pivot, pivot_color, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(pivot, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_clear_flag(pivot, LV_OBJ_FLAG_CLICKABLE);
}

/* Draw all present children of the screen into one PSRAM image. Then replace the children
 * with that image. */
static void freeze_static_layer(lv_obj_t *screen)
{
    uint32_t size = lv_snapshot_buf_size_needed(screen, LV_IMG_CF_TRUE_COLOR);
    void *buf = heap_caps_malloc(size, MALLOC_CAP_SPIRAM);
    lv_img_dsc_t *dsc = heap_caps_malloc(sizeof(lv_img_dsc_t), MALLOC_CAP_SPIRAM);
    assert(buf && dsc);

    int64_t start = esp_timer_get_time();
    lv_res_t res = lv_snapshot_take_to_buf(screen, LV_IMG_CF_TRUE_COLOR, dsc, buf, size);
    assert(res == LV_RES_OK && dsc->header.w == LCD_H_RES && dsc->header.h == LCD_V_RES);
    ESP_LOGI(TAG, "Static layer drawn in %lld ms", (esp_timer_get_time() - start) / 1000);

    lv_obj_clean(screen);
    lv_obj_t *img = lv_img_create(screen);
    lv_img_set_src(img, dsc);
    lv_obj_set_pos(img, 0, 0);
}

/* ---------------------------------------------------------------------------
 * Buttons.
 * ------------------------------------------------------------------------- */

/* user_data points to the variable that holds the target screen. The callback reads the
 * variable at click time, because the target screen does not exist when the button is made. */
static void on_screen_button(lv_event_t *e)
{
    lv_obj_t **target_screen = lv_event_get_user_data(e);
    ESP_LOGD(TAG, "Screen change: %s", *target_screen == s_screen_main ? "main" : "secondary");
    lv_scr_load(*target_screen);
}

static void create_button(lv_obj_t *parent, const char *text, lv_obj_t **target_screen)
{
    lv_obj_t *btn = lv_btn_create(parent);
    lv_obj_set_pos(btn, 660, 400);
    lv_obj_set_size(btn, 110, 60);
    lv_obj_set_style_bg_color(btn, COLOR_ACCENT, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(btn, COLOR_TEXT, LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_outline_width(btn, 4, LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_outline_color(btn, COLOR_ACCENT, LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_outline_pad(btn, 0, LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_add_event_cb(btn, on_screen_button, LV_EVENT_CLICKED, target_screen);

    lv_obj_t *label = lv_label_create(btn);
    lv_label_set_text(label, text);
    lv_obj_center(label);
    lv_obj_set_style_text_font(label, &ui_font_futura_heavy_18, LV_PART_MAIN);
    lv_obj_set_style_text_color(label, COLOR_BUTTON_TEXT, LV_PART_MAIN);
}

/* ---------------------------------------------------------------------------
 * Screens.
 * ------------------------------------------------------------------------- */

static lv_obj_t *create_screen(void)
{
    lv_obj_t *screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(screen, COLOR_SCREEN, LV_PART_MAIN);
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    return screen;
}

/* The spinner has its own animation. To stop it, delete the spinner. To start it, make it again. */
static void create_gps_spinner(lv_obj_t *screen)
{
    s_gps_spinner = lv_spinner_create(screen, 1000, 60);
    lv_obj_set_pos(s_gps_spinner, 670, 29);
    lv_obj_set_size(s_gps_spinner, 80, 80);
    lv_obj_set_style_arc_color(s_gps_spinner, COLOR_ACCENT, LV_PART_INDICATOR);
    if (s_data.gps_fix) {
        lv_obj_add_flag(s_gps_spinner, LV_OBJ_FLAG_HIDDEN);
    }
}

static lv_obj_t *create_main_screen(lv_coord_t *pivot_size, lv_color_t *pivot_color)
{
    lv_obj_t *screen = create_screen();

    lv_obj_t *speedo = create_dial(screen, &SPEEDOMETER);
    create_label(speedo, 181, 104, "km/h", &ui_font_futura_heavy_26);
    create_label(speedo, 154, 362, "VDO", &ui_font_organetto_expb_old_28);
    static const lv_point_t fifty_mark[] = { { 0, 0 }, { 6, 26 } };
    lv_obj_t *mark = lv_line_create(speedo);
    lv_line_set_points(mark, fifty_mark, 2);
    lv_obj_set_pos(mark, 167, 3);
    lv_obj_set_style_line_color(mark, COLOR_ACCENT, LV_PART_MAIN);
    lv_obj_set_style_line_width(mark, 7, LV_PART_MAIN);

    /* The pivot style comes from the theme. Read it before the meter is deleted. */
    *pivot_size = lv_obj_get_style_width(speedo, LV_PART_INDICATOR);
    *pivot_color = lv_obj_get_style_bg_color(speedo, LV_PART_INDICATOR);

    init_needle(&s_needles[NEEDLE_SPEED], speedo, &SPEEDOMETER, &s_data.speed_kmh);
    freeze_static_layer(screen);

    create_needle_objects(&s_needles[NEEDLE_SPEED], screen, &SPEEDOMETER, *pivot_size, *pivot_color);
    create_button(screen, "Monitor", &s_screen_secondary);

    create_gps_spinner(screen);

    s_gps_label = lv_label_create(screen);
    lv_obj_set_pos(s_gps_label, 675, 115);
    lv_label_set_text(s_gps_label, "Warten auf \nSatelliten...");
    lv_obj_set_style_text_color(s_gps_label, COLOR_TEXT, LV_PART_MAIN);
    lv_obj_set_style_text_font(s_gps_label, &ui_font_din_20, LV_PART_MAIN);
    lv_obj_set_style_text_align(s_gps_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    return screen;
}

static lv_obj_t *create_secondary_screen(lv_coord_t pivot_size, lv_color_t pivot_color)
{
    lv_obj_t *screen = create_screen();

    lv_obj_t *oil = create_dial(screen, &OIL_GAUGE);
    create_label(oil, 83, 56, "°C", &lv_font_montserrat_22);
    create_icon(oil, 38, 103, &img_icon_oil_alpha, 120);

    lv_obj_t *water = create_dial(screen, &WATER_GAUGE);
    create_label(water, 83, 56, "°C", &lv_font_montserrat_22);
    create_icon(water, 36, 103, &img_icon_water_alpha, 100);

    lv_obj_t *battery = create_dial(screen, &BATTERY_GAUGE);
    create_icon(battery, 18, 68, &img_icon_bat_alpha, 120);

    create_label(screen, 95, 71, "Wasser", &ui_font_futura_heavy_26);
    create_label(screen, 584, 71, "Schmierung", &ui_font_futura_heavy_26);
    create_label(screen, 352, 71, "Batterie", &ui_font_futura_heavy_26);
    create_label(screen, 339, 411, "VDO", &ui_font_organetto_expb_old_28);

    init_needle(&s_needles[NEEDLE_OIL], oil, &OIL_GAUGE, &s_data.oil_temp_c);
    init_needle(&s_needles[NEEDLE_WATER], water, &WATER_GAUGE, &s_data.water_temp_c);
    init_needle(&s_needles[NEEDLE_BATTERY], battery, &BATTERY_GAUGE, &s_data.battery_v);
    freeze_static_layer(screen);

    create_needle_objects(&s_needles[NEEDLE_OIL], screen, &OIL_GAUGE, pivot_size, pivot_color);
    create_needle_objects(&s_needles[NEEDLE_WATER], screen, &WATER_GAUGE, pivot_size, pivot_color);
    create_needle_objects(&s_needles[NEEDLE_BATTERY], screen, &BATTERY_GAUGE, pivot_size, pivot_color);
    create_button(screen, "Main", &s_screen_main);
    return screen;
}

void dashboard_create(void)
{
    lv_disp_t *disp = lv_disp_get_default();
    lv_theme_t *theme = lv_theme_default_init(disp, lv_palette_main(LV_PALETTE_BLUE),
                                              lv_palette_main(LV_PALETTE_RED), false, LV_FONT_DEFAULT);
    lv_disp_set_theme(disp, theme);

    lv_coord_t pivot_size;
    lv_color_t pivot_color;
    s_screen_main = create_main_screen(&pivot_size, &pivot_color);
    s_screen_secondary = create_secondary_screen(pivot_size, pivot_color);

    dashboard_update(1.0f);
    lv_scr_load(s_screen_main);
}

/* ---------------------------------------------------------------------------
 * Frame update.
 * ------------------------------------------------------------------------- */

static void update_needle(needle_t *needle, float filter_gain)
{
    float target = fminf(fmaxf(*needle->source, needle->min), needle->max);
    needle->shown += (target - needle->shown) * filter_gain;

    float fraction = (needle->shown - needle->min) / (needle->max - needle->min);
    float angle = (needle->angle_start_deg + fraction * needle->angle_range_deg) * DEG_TO_RAD;
    lv_point_t tip = {
        .x = (lv_coord_t)lroundf(needle->center_x + cosf(angle) * needle->length),
        .y = (lv_coord_t)lroundf(needle->center_y + sinf(angle) * needle->length),
    };
    /* Do not touch LVGL if the needle stays on the same pixels. Then LVGL draws nothing. */
    if (tip.x == needle->tip.x && tip.y == needle->tip.y) {
        return;
    }
    needle->tip = tip;

    /* Put the line object on the bounding box of the needle. Thus LVGL redraws only that box. */
    lv_coord_t cx = (lv_coord_t)needle->center_x;
    lv_coord_t cy = (lv_coord_t)needle->center_y;
    lv_coord_t x0 = LV_MIN(cx, tip.x);
    lv_coord_t y0 = LV_MIN(cy, tip.y);
    needle->points[0] = (lv_point_t){ cx - x0, cy - y0 };
    needle->points[1] = (lv_point_t){ tip.x - x0, tip.y - y0 };
    lv_obj_set_pos(needle->line, x0, y0);
    lv_line_set_points(needle->line, needle->points, 2);
}

static void set_hidden(lv_obj_t *obj, bool hidden)
{
    if (lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN) != hidden) {
        if (hidden) {
            lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

void dashboard_update(float dt_s)
{
    if (s_paused) {
        return;
    }
    serialdata_get(&s_data);

    /* First-order low-pass filter. It is correct for all frame rates. */
    float filter_gain = 1.0f - expf(-dt_s / NEEDLE_SMOOTHING_S);
    for (int i = 0; i < NEEDLE_COUNT; i++) {
        update_needle(&s_needles[i], filter_gain);
    }

    set_hidden(s_gps_spinner, s_data.gps_fix);
    set_hidden(s_gps_label, s_data.gps_fix);
}

void dashboard_set_paused(bool paused)
{
    if (paused == s_paused) {
        return;
    }
    s_paused = paused;
    if (paused) {
        lv_obj_del(s_gps_spinner);
    } else {
        create_gps_spinner(s_screen_main);
    }
    ESP_LOGD(TAG, "%s", paused ? "Paused" : "Resumed");
}

void dashboard_on_long_press(lv_event_cb_t cb)
{
    lv_obj_add_event_cb(s_screen_main, cb, LV_EVENT_LONG_PRESSED, NULL);
    lv_obj_add_event_cb(s_screen_secondary, cb, LV_EVENT_LONG_PRESSED, NULL);
}
