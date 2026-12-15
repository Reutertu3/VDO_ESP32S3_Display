/*
 * VDO dashboard, start and UI loop.
 *
 * Core 0: app_main (start only), UART task, touch task, LCD bounce buffer interrupt.
 * Core 1: UI task. Only this task calls LVGL after the start.
 */
#include "calib.h"
#include "config.h"
#include "dashboard.h"
#include "display.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "infomenu.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "serialdata.h"
#include "touch.h"

static const char *TAG = "main";

#define FPS_LOG_PERIOD_US (5 * 1000 * 1000)

/* One loop cycle is one panel frame:
 * 0. Tell LVGL the elapsed time. No timer interrupt is necessary for this.
 * 1. Move the needles to the newest data.
 * 2. LVGL draws the changed areas and shows the frame. The flush waits for the panel frame.
 * 3. If LVGL had nothing to draw, wait for the next panel frame. */
static void ui_task(void *arg)
{
    int64_t last_us = esp_timer_get_time();
    int64_t log_us = last_us;
    uint32_t last_ms = (uint32_t)(last_us / 1000);
    uint32_t log_frames = 0;
    int64_t render_max_us = 0;
    int64_t render_sum_us = 0;
    bool backlight_on = false;

    while (true) {
        int64_t now_us = esp_timer_get_time();
        uint32_t now_ms = (uint32_t)(now_us / 1000);
        lv_tick_inc(now_ms - last_ms);
        last_ms = now_ms;

        dashboard_update((float)(now_us - last_us) / 1e6f);
        last_us = now_us;

        uint32_t frames = display_frame_count();
        int64_t wait_before_us = display_flush_wait_us();
        int64_t handler_start_us = esp_timer_get_time();
        lv_timer_handler();
        int64_t render_us = esp_timer_get_time() - handler_start_us - (display_flush_wait_us() - wait_before_us);
        render_sum_us += render_us;
        render_max_us = LV_MAX(render_max_us, render_us);
        if (display_frame_count() == frames) {
            display_wait_frame(20);
        } else if (!backlight_on) {
            display_backlight_on();   /* The first frame is on the panel. */
            backlight_on = true;
        }

        if (now_us - log_us >= FPS_LOG_PERIOD_US) {
            uint32_t total = display_frame_count();
            uint32_t count = total - log_frames;
            ESP_LOGI(TAG, "%.1f FPS", (float)count * 1e6f / (float)(now_us - log_us));
            /* Render time = LVGL time per frame without the wait for the panel.
             * It must stay below one panel frame (LCD_FRAME_US). Lost panel frames must not increase. */
            ESP_LOGD(TAG, "Render time: average %.2f ms, maximum %.2f ms. Lost panel frames: %lu",
                     count ? (float)render_sum_us / (float)count / 1000.0f : 0.0f, (float)render_max_us / 1000.0f,
                     (unsigned long)display_lost_frames());
            log_frames = total;
            log_us = now_us;
            render_sum_us = 0;
            render_max_us = 0;
        }
    }
}

/* Log tags of this firmware. DEBUG_MESSAGES sets these tags to the debug level. */
static const char *const LOG_TAGS[] = { "main", "display", "dashboard", "serialdata", "touch", "infomenu", "calib" };

void app_main(void)
{
    for (size_t i = 0; i < sizeof(LOG_TAGS) / sizeof(LOG_TAGS[0]); i++) {
        esp_log_level_set(LOG_TAGS[i], DEBUG_MESSAGES ? ESP_LOG_DEBUG : ESP_LOG_INFO);
    }
    display_init();      /* On core 0: the panel interrupt then runs on core 0. */
    calib_init();
    dashboard_create();
    touch_init();
    infomenu_init();
    serialdata_start();
    xTaskCreatePinnedToCore(ui_task, "ui", UI_TASK_STACK, NULL, UI_TASK_PRIORITY, NULL, UI_TASK_CORE);
}
