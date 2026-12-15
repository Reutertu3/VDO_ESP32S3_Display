/*
 * GT911 touch controller.
 *
 * The I2C read takes approximately 1 ms. Thus a task on core 0 reads the controller.
 * The task keeps the last result in one 32-bit word. The LVGL read callback on core 1 only
 * reads that word. A 32-bit read is atomic, thus x, y and state always agree.
 */
#include "touch.h"

#include <stdint.h>

#include "config.h"
#include "driver/i2c_master.h"
#include "esp_lcd_touch_gt911.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"

static const char *TAG = "touch";

/* Bit 31: pressed. Bits 16...30: x. Bits 0...15: y. */
static volatile uint32_t s_touch_state;

static void touch_task(void *arg)
{
    esp_lcd_touch_handle_t tp = arg;
    while (true) {
        esp_lcd_touch_point_data_t point;
        uint8_t count = 0;
        bool pressed = esp_lcd_touch_read_data(tp) == ESP_OK &&
                       esp_lcd_touch_get_data(tp, &point, &count, 1) == ESP_OK && count > 0;
        uint32_t state = pressed ? (1u << 31) | ((uint32_t)(point.x & 0x7FFF) << 16) | point.y : 0;
        if ((state >> 31) != (s_touch_state >> 31)) {
            ESP_LOGD(TAG, "%s x=%u y=%u", pressed ? "Press" : "Release", point.x, point.y);
        }
        s_touch_state = state;
        vTaskDelay(pdMS_TO_TICKS(TOUCH_POLL_MS));
    }
}

static void lvgl_read_cb(lv_indev_drv_t *drv, lv_indev_data_t *data)
{
    uint32_t state = s_touch_state;
    data->state = (state >> 31) ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    if (data->state == LV_INDEV_STATE_PRESSED) {
        data->point.x = (state >> 16) & 0x7FFF;
        data->point.y = state & 0xFFFF;
    }
}

void touch_init(void)
{
    const i2c_master_bus_config_t bus_config = {
        .i2c_port = TOUCH_I2C_PORT,
        .sda_io_num = TOUCH_PIN_SDA,
        .scl_io_num = TOUCH_PIN_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    i2c_master_bus_handle_t bus = NULL;
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus));

    esp_lcd_panel_io_handle_t io = NULL;
    esp_lcd_panel_io_i2c_config_t io_config = ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG();
    io_config.scl_speed_hz = TOUCH_I2C_HZ;
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_i2c(bus, &io_config, &io));

    esp_lcd_touch_config_t tp_config = {
        .x_max = LCD_H_RES,
        .y_max = LCD_V_RES,
        .rst_gpio_num = -1,
        .int_gpio_num = -1,
    };
    esp_lcd_touch_handle_t tp = NULL;
    esp_err_t err = esp_lcd_touch_new_i2c_gt911(io, &tp_config, &tp);
    if (err != ESP_OK) {
        /* The dashboard must operate without touch. Thus do not stop here. */
        ESP_LOGE(TAG, "GT911 not found (%s). Touch is disabled.", esp_err_to_name(err));
        return;
    }
    xTaskCreatePinnedToCore(touch_task, "touch", 3072, tp, IO_TASK_PRIORITY, NULL, IO_TASK_CORE);

    static lv_indev_drv_t indev_drv;
    lv_indev_drv_init(&indev_drv);
    indev_drv.type = LV_INDEV_TYPE_POINTER;
    indev_drv.read_cb = lvgl_read_cb;
    indev_drv.long_press_time = TOUCH_LONG_PRESS_MS;
    lv_indev_drv_register(&indev_drv);
}
