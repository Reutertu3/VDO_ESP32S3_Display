/*
 * Vehicle data UART: receiver task, line parser and shared data.
 * The protocol is in serialdata.h.
 *
 * Define SERIALDATA_HOST_TEST to compile only the parser on a PC (see test/test_serialdata.c).
 */
#include "serialdata.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------------------
 * Parser (no ESP-IDF dependencies).
 * ------------------------------------------------------------------------- */

typedef struct {
    const char *key;
    float min;
    float max;
} field_t;

enum { FIELD_SPD, FIELD_WTR, FIELD_OIL, FIELD_BAT, FIELD_GPS, FIELD_COUNT };

static const field_t FIELDS[FIELD_COUNT] = {
    [FIELD_SPD] = { "SPD", 0.0f, 400.0f },
    [FIELD_WTR] = { "WTR", -40.0f, 200.0f },
    [FIELD_OIL] = { "OIL", -40.0f, 200.0f },
    [FIELD_BAT] = { "BAT", 0.0f, 40.0f },
    [FIELD_GPS] = { "GPS", 0.0f, 1.0f },
};

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

/* If the line has a "*HH" checksum: verify it and remove it from the line.
 * Return false if the checksum is present but not correct. */
static bool check_and_strip_checksum(char *line)
{
    char *star = strchr(line, '*');
    if (star == NULL) {
        return true;
    }
    int hi = hex_digit(star[1]);
    int lo = (hi < 0) ? -1 : hex_digit(star[2]);
    if (lo < 0 || star[3] != '\0') {
        return false;
    }
    uint8_t sum = 0;
    for (const char *p = line; p < star; p++) {
        sum ^= (uint8_t)*p;
    }
    *star = '\0';
    return sum == (uint8_t)(hi * 16 + lo);
}

int serialdata_parse_line(char *line, vehicle_data_t *data)
{
    if (!check_and_strip_checksum(line)) {
        return 0;
    }

    int accepted = 0;
    char *save = NULL;
    for (char *item = strtok_r(line, ",", &save); item != NULL; item = strtok_r(NULL, ",", &save)) {
        char *equals = strchr(item, '=');
        if (equals == NULL) {
            continue;
        }
        *equals = '\0';
        const char *value_text = equals + 1;

        char *end = NULL;
        float value = strtof(value_text, &end);
        if (end == value_text || *end != '\0' || !isfinite(value)) {
            continue;
        }

        for (int i = 0; i < FIELD_COUNT; i++) {
            if (strcmp(item, FIELDS[i].key) != 0) {
                continue;
            }
            if (value < FIELDS[i].min || value > FIELDS[i].max) {
                break;
            }
            switch (i) {
            case FIELD_SPD: data->speed_kmh = value; break;
            case FIELD_WTR: data->water_temp_c = value; break;
            case FIELD_OIL: data->oil_temp_c = value; break;
            case FIELD_BAT: data->battery_v = value; break;
            case FIELD_GPS: data->gps_fix = value >= 0.5f; break;
            }
            accepted++;
            break;
        }
    }
    return accepted;
}

#ifndef SERIALDATA_HOST_TEST
/* ---------------------------------------------------------------------------
 * UART task and shared data (ESP-IDF).
 * ------------------------------------------------------------------------- */
#include "config.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "serialdata";

#define LINE_MAX_LEN   128
#define UART_RX_BUFFER 1024

static vehicle_data_t s_data;
static serialdata_stats_t s_stats = { .demo = SERIAL_DEMO_MODE };
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;

void serialdata_get(vehicle_data_t *out)
{
    taskENTER_CRITICAL(&s_lock);
    *out = s_data;
    taskEXIT_CRITICAL(&s_lock);
}

void serialdata_get_stats(serialdata_stats_t *out)
{
    taskENTER_CRITICAL(&s_lock);
    *out = s_stats;
    taskEXIT_CRITICAL(&s_lock);
}

static void publish(const vehicle_data_t *data)
{
    taskENTER_CRITICAL(&s_lock);
    s_data = *data;
    taskEXIT_CRITICAL(&s_lock);
}

#if !SERIAL_DEMO_MODE
/* Count one received line. Call it from the UART task only. */
static void count_line(bool accepted)
{
    int64_t now_us = esp_timer_get_time();
    taskENTER_CRITICAL(&s_lock);
    if (accepted) {
        s_stats.lines_accepted++;
        s_stats.last_accepted_us = now_us;
    } else {
        s_stats.lines_rejected++;
    }
    taskEXIT_CRITICAL(&s_lock);
}
#endif

#if SERIAL_DEMO_MODE
/* Test data: all needles move slowly from minimum to maximum and back. */
static void serial_task(void *arg)
{
    ESP_LOGW(TAG, "Demo mode: UART is not used");
    vehicle_data_t data = { .battery_v = 12.0f };
    TickType_t last_wake = xTaskGetTickCount();
    for (uint32_t step = 0;; step++) {
        float phase = (float)step * 0.02f;               /* 20 ms per step */
        float wave = 0.5f - 0.5f * cosf(phase * 0.6f);   /* 0 ... 1 */
        data.speed_kmh = wave * 110.0f;
        data.water_temp_c = 40.0f + wave * 100.0f;
        data.oil_temp_c = 140.0f - wave * 100.0f;
        data.battery_v = 8.0f + wave * 8.0f;
        data.gps_fix = (step / 250) % 2;                 /* Change every 5 s */
        publish(&data);
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(20));
    }
}
#else
static void serial_task(void *arg)
{
    const uart_config_t uart_config = {
        .baud_rate = SERIAL_BAUD_RATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_driver_install(SERIAL_UART_NUM, UART_RX_BUFFER, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(SERIAL_UART_NUM, &uart_config));
    ESP_ERROR_CHECK(uart_set_pin(SERIAL_UART_NUM, SERIAL_PIN_TX, SERIAL_PIN_RX, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    ESP_LOGI(TAG, "UART%d at %d baud, RX IO%d", SERIAL_UART_NUM, SERIAL_BAUD_RATE, SERIAL_PIN_RX);

    vehicle_data_t data = {0};
    char line[LINE_MAX_LEN];
    size_t len = 0;
    bool overflow = false;
    uint8_t chunk[64];

    while (true) {
        int count = uart_read_bytes(SERIAL_UART_NUM, chunk, sizeof(chunk), pdMS_TO_TICKS(50));
        for (int i = 0; i < count; i++) {
            char c = (char)chunk[i];
            if (c == '\r') {
                continue;
            }
            if (c != '\n') {
                if (len < sizeof(line) - 1) {
                    line[len++] = c;
                } else {
                    overflow = true;   /* Line too long: ignore it up to the next line end. */
                }
                continue;
            }
            line[len] = '\0';
            if (overflow) {
                ESP_LOGD(TAG, "Rejected: line longer than %d characters", LINE_MAX_LEN - 1);
                count_line(false);
            } else if (len > 0) {
                ESP_LOGD(TAG, "RX: %s", line);
                if (serialdata_parse_line(line, &data) > 0) {
                    publish(&data);
                    count_line(true);
                } else {
                    ESP_LOGD(TAG, "Rejected: wrong checksum or no valid value");
                    count_line(false);
                }
            }
            len = 0;
            overflow = false;
        }
    }
}
#endif /* SERIAL_DEMO_MODE */

void serialdata_start(void)
{
    xTaskCreatePinnedToCore(serial_task, "serial", 4096, NULL, IO_TASK_PRIORITY, NULL, IO_TASK_CORE);
}
#endif /* SERIALDATA_HOST_TEST */
