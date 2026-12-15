/*
 * PC screenshot tool. It runs the real dashboard code (main/dashboard.c) with LVGL on a PC
 * and writes each screen as a PPM image. build.sh converts the images to PNG.
 */
#include <stdio.h>

#include "calib.h"
#include "config.h"
#include "dashboard.h"
#include "display.h"
#include "infomenu.h"
#include "lvgl.h"
#include "serialdata.h"

static vehicle_data_t s_data;
static lv_color_t s_frame[LCD_H_RES * LCD_V_RES];

/* Replaces the UART task: the dashboard reads this test data. */
void serialdata_get(vehicle_data_t *out)
{
    *out = s_data;
}

/* Typical link state for the information menu. */
void serialdata_get_stats(serialdata_stats_t *out)
{
    *out = (serialdata_stats_t){ .lines_accepted = 18342, .lines_rejected = 3, .last_accepted_us = 3723000000 - 80000 };
}

/* The screenshots show the original colours: no conversion. */
static calib_t s_calib = CALIB_NEUTRAL;
calib_t calib_get(void) { return s_calib; }
void calib_apply(const calib_t *c) { s_calib = *c; }
void calib_save(void) { }

uint32_t display_lost_frames(void)
{
    return 0;
}

static void flush_cb(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_map)
{
    lv_disp_flush_ready(drv);   /* Direct mode: LVGL already drew into s_frame. */
}

static void render(void)
{
    for (int i = 0; i < 20; i++) {
        dashboard_update(1.0f);   /* Large time step: the needles go to the data value. */
        lv_tick_inc(33);
        lv_timer_handler();
    }
    lv_obj_invalidate(lv_scr_act());
    lv_refr_now(NULL);
}

static void save(const char *path)
{
    FILE *f = fopen(path, "wb");
    fprintf(f, "P6\n%d %d\n255\n", LCD_H_RES, LCD_V_RES);
    for (int i = 0; i < LCD_H_RES * LCD_V_RES; i++) {
        lv_color_t c = s_frame[i];
        unsigned char rgb[3] = { (c.ch.red * 255) / 31, (c.ch.green * 255) / 63, (c.ch.blue * 255) / 31 };
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
    printf("Wrote %s\n", path);
}

/* Push the screen button, as a touch would do. */
static void push_screen_button(void)
{
    lv_obj_t *screen = lv_scr_act();
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(screen); i++) {
        lv_obj_t *child = lv_obj_get_child(screen, i);
        if (lv_obj_check_type(child, &lv_btn_class)) {
            lv_event_send(child, LV_EVENT_CLICKED, NULL);
            return;
        }
    }
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    char path[512];

    lv_init();
    static lv_disp_draw_buf_t draw_buf;
    lv_disp_draw_buf_init(&draw_buf, s_frame, NULL, LCD_H_RES * LCD_V_RES);
    static lv_disp_drv_t drv;
    lv_disp_drv_init(&drv);
    drv.hor_res = LCD_H_RES;
    drv.ver_res = LCD_V_RES;
    drv.flush_cb = flush_cb;
    drv.draw_buf = &draw_buf;
    drv.direct_mode = true;
    lv_disp_drv_register(&drv);

    s_data = (vehicle_data_t){ .speed_kmh = 0, .water_temp_c = 40, .oil_temp_c = 40, .battery_v = 8, .gps_fix = false };
    dashboard_create();
    render();
    snprintf(path, sizeof(path), "%s/screen_main_gps_wait.ppm", dir);
    save(path);

    s_data = (vehicle_data_t){ .speed_kmh = 87, .water_temp_c = 92, .oil_temp_c = 104, .battery_v = 13.8f, .gps_fix = true };
    render();
    snprintf(path, sizeof(path), "%s/screen_main.ppm", dir);
    save(path);

    push_screen_button();
    render();
    snprintf(path, sizeof(path), "%s/screen_secondary.ppm", dir);
    save(path);

    infomenu_open();
    render();
    snprintf(path, sizeof(path), "%s/screen_info.ppm", dir);
    save(path);

    infomenu_show_colour();
    render();
    snprintf(path, sizeof(path), "%s/screen_colour.ppm", dir);
    save(path);
    return 0;
}
