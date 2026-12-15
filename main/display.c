/*
 * RGB panel driver and LVGL display port.
 *
 * Buffer method:
 * - The panel driver keeps two full frame buffers in PSRAM.
 * - LVGL uses "direct mode". LVGL draws only the changed areas, directly into the frame
 *   buffer that the panel does not show.
 * - At the end of a frame, the flush callback tells the panel driver to show that buffer.
 *   The callback then waits until the panel starts to read the new buffer.
 *   Thus LVGL never writes into the buffer that the panel shows (no tearing).
 * - LVGL copies the changed areas into the other buffer before the next frame ("sync areas").
 *
 * The UI loop is locked to the panel frame rate.
 */
#include "display.h"

#include "config.h"
#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_err.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_rgb.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lvgl.h"

static const char *TAG = "display";

static esp_lcd_panel_handle_t s_panel;
static SemaphoreHandle_t s_frame_sem;   /* Given by the panel interrupt at each frame start. */
static volatile uint32_t s_frame_count;
static volatile int64_t s_flush_wait_us;  /* Total time that the flush waited for the panel. */
static int64_t s_signal_start_us;         /* Time when the panel signals started. */
static volatile uint32_t s_lost_frames;
static const uint16_t *s_lut;             /* Colour table of the calibration. NULL = no conversion. */   /* Panel frames that the bounce buffer did not complete. */

/* Panel interrupt: the panel started a new frame. The old frame buffer is now free. */
static bool IRAM_ATTR on_frame_start(esp_lcd_panel_handle_t panel, const esp_lcd_rgb_panel_event_data_t *event, void *ctx)
{
    BaseType_t task_woken = pdFALSE;

    /* A frame period of more than 1.5 frames shows a lost panel frame: the bounce buffer copy
     * was too late, and the driver restarted the panel DMA at VSYNC. The image then tears. */
    static int64_t last_us;
    int64_t now_us = esp_timer_get_time();
    if (last_us != 0 && now_us - last_us > LCD_FRAME_US * 3 / 2) {
        s_lost_frames++;
    }
    last_us = now_us;

    xSemaphoreGiveFromISR(s_frame_sem, &task_woken);
    return task_woken == pdTRUE;
}

/* Convert one drawn area of the frame buffer through the colour table.
 * In direct mode, LVGL draws each area completely again (from the static layer, which has the
 * original colours) before it calls the flush. The areas that LVGL copies from the other buffer
 * are already converted. Thus each pixel is converted one time. */
static void convert_area(const lv_area_t *area, lv_color_t *fb)
{
    uint16_t *base = (uint16_t *)fb;
    const uint16_t *lut = s_lut;
    int w = lv_area_get_width(area);
    for (lv_coord_t y = area->y1; y <= area->y2; y++) {
        uint16_t *p = base + (size_t)y * LCD_H_RES + area->x1;
        for (int x = 0; x < w; x++) {
            p[x] = lut[p[x]];
        }
    }
}

static void flush_cb(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_map)
{
    if (s_lut != NULL) {
        /* In direct mode, "area" is the full display. The area that LVGL drew is the clip area. */
        convert_area(drv->draw_ctx->clip_area, color_map);
    }
    /* In direct mode, LVGL already drew into the frame buffer. Only the last flush of a
     * frame must do work: show the buffer. */
    if (lv_disp_flush_is_last(drv)) {
        /* color_map is a frame buffer of the driver. Thus the driver does not copy data.
         * It only selects this buffer for the next panel frame.
         * Give only one line: the driver writes the cache back for the lines of the call, with
         * the interrupts off. A full frame (768 KB) stops the bounce buffer interrupt for too long.
         * The panel then loses a frame, and the image tears. The bounce buffer reads through
         * the same cache. Thus it does not need the write-back. */
        esp_lcd_panel_draw_bitmap(s_panel, 0, 0, LCD_H_RES, 1, color_map);

        /* Remove an old signal. Then wait for the frame that uses the new buffer.
         * Do these steps in this sequence: if the frame starts between the two steps,
         * we wait one frame too long. That is safe. The opposite sequence can cause tearing. */
        xSemaphoreTake(s_frame_sem, 0);
        int64_t wait_start = esp_timer_get_time();
        xSemaphoreTake(s_frame_sem, pdMS_TO_TICKS(100));
        s_flush_wait_us += esp_timer_get_time() - wait_start;
        s_frame_count++;
    }
    lv_disp_flush_ready(drv);
}

void display_wait_frame(uint32_t timeout_ms)
{
    xSemaphoreTake(s_frame_sem, pdMS_TO_TICKS(timeout_ms));
}

uint32_t display_frame_count(void)
{
    return s_frame_count;
}

int64_t display_flush_wait_us(void)
{
    return s_flush_wait_us;
}

void display_set_lut(const uint16_t *lut)
{
    s_lut = lut;
    /* The frame buffers keep the old colours. Thus draw the full display again. */
    lv_obj_invalidate(lv_scr_act());
}

uint32_t display_lost_frames(void)
{
    return s_lost_frames;
}

void display_init(void)
{
    s_frame_sem = xSemaphoreCreateBinary();
    assert(s_frame_sem);

    gpio_config_t bk_gpio = {
        .mode = GPIO_MODE_OUTPUT,
        .pin_bit_mask = 1ULL << PIN_NUM_BK_LIGHT,
    };
    ESP_ERROR_CHECK(gpio_config(&bk_gpio));
    gpio_set_level(PIN_NUM_BK_LIGHT, !LCD_BK_LIGHT_ON_LEVEL);

    esp_lcd_rgb_panel_config_t panel_config = {
        .data_width = 16,
        .num_fbs = 2,
        .bounce_buffer_size_px = LCD_BOUNCE_BUFFER_LINES * LCD_H_RES,
        .clk_src = LCD_CLK_SRC_DEFAULT,
        .disp_gpio_num = PIN_NUM_DISP_EN,
        .pclk_gpio_num = PIN_NUM_PCLK,
        .vsync_gpio_num = PIN_NUM_VSYNC,
        .hsync_gpio_num = PIN_NUM_HSYNC,
        .de_gpio_num = PIN_NUM_DE,
        .data_gpio_nums = {
            PIN_NUM_DATA0, PIN_NUM_DATA1, PIN_NUM_DATA2, PIN_NUM_DATA3,
            PIN_NUM_DATA4, PIN_NUM_DATA5, PIN_NUM_DATA6, PIN_NUM_DATA7,
            PIN_NUM_DATA8, PIN_NUM_DATA9, PIN_NUM_DATA10, PIN_NUM_DATA11,
            PIN_NUM_DATA12, PIN_NUM_DATA13, PIN_NUM_DATA14, PIN_NUM_DATA15,
        },
        .timings = {
            .pclk_hz = LCD_PIXEL_CLOCK_HZ,
            .h_res = LCD_H_RES,
            .v_res = LCD_V_RES,
            .hsync_back_porch = LCD_HSYNC_BACK_PORCH,
            .hsync_front_porch = LCD_HSYNC_FRONT_PORCH,
            .hsync_pulse_width = LCD_HSYNC_PULSE_WIDTH,
            .vsync_back_porch = LCD_VSYNC_BACK_PORCH,
            .vsync_front_porch = LCD_VSYNC_FRONT_PORCH,
            .vsync_pulse_width = LCD_VSYNC_PULSE_WIDTH,
            .flags.pclk_active_neg = true,
        },
        .flags.fb_in_psram = true,
    };
    ESP_ERROR_CHECK(esp_lcd_new_rgb_panel(&panel_config, &s_panel));

    /* With a bounce buffer, the driver changes the frame buffer when the bounce buffer
     * starts a new frame. Without a bounce buffer, the change occurs at VSYNC. */
    esp_lcd_rgb_panel_event_callbacks_t callbacks = {0};
#if LCD_BOUNCE_BUFFER_LINES > 0
    callbacks.on_frame_buf_complete = on_frame_start;
#else
    callbacks.on_vsync = on_frame_start;
#endif
    ESP_ERROR_CHECK(esp_lcd_rgb_panel_register_event_callbacks(s_panel, &callbacks, NULL));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(s_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(s_panel));
    s_signal_start_us = esp_timer_get_time();

    void *fb0 = NULL;
    void *fb1 = NULL;
    ESP_ERROR_CHECK(esp_lcd_rgb_panel_get_frame_buffer(s_panel, 2, &fb0, &fb1));

    lv_init();

    static lv_disp_draw_buf_t draw_buf;
    lv_disp_draw_buf_init(&draw_buf, fb0, fb1, LCD_H_RES * LCD_V_RES);

    static lv_disp_drv_t disp_drv;
    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res = LCD_H_RES;
    disp_drv.ver_res = LCD_V_RES;
    disp_drv.flush_cb = flush_cb;
    disp_drv.draw_buf = &draw_buf;
    disp_drv.direct_mode = true;
    lv_disp_drv_register(&disp_drv);

    ESP_LOGI(TAG, "Panel %dx%d, PCLK %d MHz, refresh rate %.1f Hz, PSRAM %d MHz", LCD_H_RES, LCD_V_RES,
             LCD_PIXEL_CLOCK_HZ / 1000000, 1e6 / LCD_FRAME_US, CONFIG_SPIRAM_SPEED);
}

/* ST7262 power-on sequence (data sheet 4.4, T2): the backlight must come on
 * 250 ms or more after the display signals start. */
#define BACKLIGHT_DELAY_US (250 * 1000)

void display_backlight_on(void)
{
    int64_t remaining_us = BACKLIGHT_DELAY_US - (esp_timer_get_time() - s_signal_start_us);
    if (remaining_us > 0) {
        vTaskDelay(pdMS_TO_TICKS(remaining_us / 1000 + 1));
    }
    gpio_set_level(PIN_NUM_BK_LIGHT, LCD_BK_LIGHT_ON_LEVEL);
}
