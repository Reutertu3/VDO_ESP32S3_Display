/*
 * Colour calibration: table calculation (no ESP-IDF dependencies), NVS storage and apply.
 */
#include "calib.h"

#include <math.h>

const uint8_t calib_min[CALIB_COUNT] = { 0, 50, 50, 50, 50, 50 };
const uint8_t calib_max[CALIB_COUNT] = { 200, 150, 200, 150, 150, 150 };
const char *const calib_names[CALIB_COUNT] = { "Saturation", "Contrast", "Gamma", "Red", "Green", "Blue" };

void calib_clamp(calib_t *c)
{
    uint8_t *v = &c->saturation;
    for (int i = 0; i < CALIB_COUNT; i++) {
        v[i] = v[i] < calib_min[i] ? calib_min[i] : v[i] > calib_max[i] ? calib_max[i] : v[i];
    }
}

bool calib_is_neutral(const calib_t *c)
{
    const uint8_t *v = &c->saturation;
    for (int i = 0; i < CALIB_COUNT; i++) {
        if (v[i] != 100) {
            return false;
        }
    }
    return true;
}

static float clamp01(float x)
{
    return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x;
}

void calib_make_lut(const calib_t *c, uint16_t *lut)
{
    const float gain[3] = { c->red / 100.0f, c->green / 100.0f, c->blue / 100.0f };
    const float sat = c->saturation / 100.0f, con = c->contrast / 100.0f, gam = c->gamma / 100.0f;

    /* The curve of one channel after the mix: contrast about the middle, then gamma.
     * 256 steps are sufficient for 6 bits. */
    uint8_t curve[256];
    for (int i = 0; i < 256; i++) {
        curve[i] = (uint8_t)lrintf(255.0f * powf(clamp01((i / 255.0f - 0.5f) * con + 0.5f), gam));
    }
    for (uint32_t px = 0; px < 65536; px++) {
        float ch[3] = { (px >> 11) / 31.0f * gain[0], ((px >> 5) & 63) / 63.0f * gain[1], (px & 31) / 31.0f * gain[2] };
        float y = 0.299f * ch[0] + 0.587f * ch[1] + 0.114f * ch[2];
        uint8_t o[3];
        for (int k = 0; k < 3; k++) {
            o[k] = curve[(int)lrintf(255.0f * clamp01(y + (ch[k] - y) * sat))];
        }
        lut[px] = (uint16_t)(((o[0] * 31 + 127) / 255) << 11 | ((o[1] * 63 + 127) / 255) << 5 | ((o[2] * 31 + 127) / 255));
    }
}

#ifndef CALIB_HOST_TEST
/* ---------------------------------------------------------------------------
 * NVS storage and apply (ESP-IDF).
 * ------------------------------------------------------------------------- */
#include "display.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_memory_utils.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "calib";

#define NVS_NAMESPACE "vdo"
#define NVS_KEY       "calib"

static calib_t s_calib = CALIB_NEUTRAL;
static uint16_t *s_lut;   /* 128 KB. Internal RAM if possible: one read for each drawn pixel. */

void calib_apply(const calib_t *c)
{
    s_calib = *c;
    calib_clamp(&s_calib);
    if (calib_is_neutral(&s_calib)) {
        display_set_lut(NULL);   /* No conversion: no cost. */
        return;
    }
    if (s_lut == NULL) {
        s_lut = heap_caps_malloc(65536 * sizeof(uint16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (s_lut == NULL) {
            s_lut = heap_caps_malloc(65536 * sizeof(uint16_t), MALLOC_CAP_SPIRAM);
        }
        assert(s_lut);
        ESP_LOGI(TAG, "Colour table in %s", esp_ptr_internal(s_lut) ? "internal RAM" : "PSRAM");
    }
    display_set_lut(NULL);   /* Do not convert with a table that is not complete. */
    calib_make_lut(&s_calib, s_lut);
    display_set_lut(s_lut);
}

calib_t calib_get(void)
{
    return s_calib;
}

void calib_save(void)
{
    nvs_handle_t nvs;
    if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs) == ESP_OK) {
        esp_err_t err = nvs_set_blob(nvs, NVS_KEY, &s_calib, sizeof(s_calib));
        if (err == ESP_OK) {
            err = nvs_commit(nvs);
        }
        nvs_close(nvs);
        ESP_LOGI(TAG, "Saved: %s", esp_err_to_name(err));
    }
}

void calib_init(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    calib_t c = CALIB_NEUTRAL;
    nvs_handle_t nvs;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &nvs) == ESP_OK) {
        size_t size = sizeof(c);
        if (nvs_get_blob(nvs, NVS_KEY, &c, &size) != ESP_OK || size != sizeof(c)) {
            c = (calib_t)CALIB_NEUTRAL;
        }
        nvs_close(nvs);
    }
    calib_apply(&c);
    ESP_LOGI(TAG, "Saturation %u, contrast %u, gamma %u, red %u, green %u, blue %u",
             s_calib.saturation, s_calib.contrast, s_calib.gamma, s_calib.red, s_calib.green, s_calib.blue);
}
#endif /* CALIB_HOST_TEST */
