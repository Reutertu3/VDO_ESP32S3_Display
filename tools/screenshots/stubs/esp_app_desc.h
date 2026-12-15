/* PC stub for the screenshot tool. */
#pragma once
typedef struct {
    const char *version, *idf_ver, *date, *time;
} esp_app_desc_t;
static inline const esp_app_desc_t *esp_app_get_description(void)
{
    static const esp_app_desc_t desc = { "1.1.0", "v6.2-beta1", "Dec 15 2026", "10:00:00" };
    return &desc;
}
