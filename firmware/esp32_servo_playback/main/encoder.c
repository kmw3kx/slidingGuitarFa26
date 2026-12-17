#include "encoder.h"
#include <stdbool.h>
#include "driver/gpio.h"
#include "driver/pulse_cnt.h"

#define ENCODER_A GPIO_NUM_32
#define ENCODER_B GPIO_NUM_33
static pcnt_unit_handle_t unit;
static bool ready;

esp_err_t encoder_init(void)
{
    pcnt_channel_handle_t a = NULL, b = NULL;
    bool enabled = false;
    esp_err_t err;
#define CHECK(call) do { err = (call); if (err != ESP_OK) goto fail; } while (0)
    const pcnt_unit_config_t config = {
        .high_limit = 30000, .low_limit = -30000,
        .flags.accum_count = 1,
    };
    CHECK(pcnt_new_unit(&config, &unit));
    const pcnt_glitch_filter_config_t filter = {.max_glitch_ns = 1000};
    CHECK(pcnt_unit_set_glitch_filter(unit, &filter));
    CHECK(gpio_pullup_en(ENCODER_A));
    CHECK(gpio_pullup_en(ENCODER_B));
    const pcnt_chan_config_t channel_a = {.edge_gpio_num = ENCODER_A, .level_gpio_num = ENCODER_B};
    const pcnt_chan_config_t channel_b = {.edge_gpio_num = ENCODER_B, .level_gpio_num = ENCODER_A};
    CHECK(pcnt_new_channel(unit, &channel_a, &a));
    CHECK(pcnt_new_channel(unit, &channel_b, &b));
    // Decode all four A/B transitions per quadrature cycle, including direction.
    CHECK(pcnt_channel_set_edge_action(a, PCNT_CHANNEL_EDGE_ACTION_DECREASE, PCNT_CHANNEL_EDGE_ACTION_INCREASE));
    CHECK(pcnt_channel_set_level_action(a, PCNT_CHANNEL_LEVEL_ACTION_KEEP, PCNT_CHANNEL_LEVEL_ACTION_INVERSE));
    CHECK(pcnt_channel_set_edge_action(b, PCNT_CHANNEL_EDGE_ACTION_INCREASE, PCNT_CHANNEL_EDGE_ACTION_DECREASE));
    CHECK(pcnt_channel_set_level_action(b, PCNT_CHANNEL_LEVEL_ACTION_KEEP, PCNT_CHANNEL_LEVEL_ACTION_INVERSE));
    // Both limit watch points are required for the driver's extended accumulator.
    CHECK(pcnt_unit_add_watch_point(unit, -30000));
    CHECK(pcnt_unit_add_watch_point(unit, 30000));
    CHECK(pcnt_unit_enable(unit));
    enabled = true;
    CHECK(pcnt_unit_clear_count(unit));
    CHECK(pcnt_unit_start(unit));
    ready = true;
    return ESP_OK;
fail:
    if (enabled) pcnt_unit_disable(unit);
    if (a) pcnt_del_channel(a);
    if (b) pcnt_del_channel(b);
    if (unit) pcnt_del_unit(unit);
    unit = NULL;
    return err;
#undef CHECK
}

esp_err_t encoder_read(int *count, int *a, int *b)
{
    if (!ready) return ESP_ERR_INVALID_STATE;
    esp_err_t err = pcnt_unit_get_count(unit, count);
    if (err == ESP_OK) {
        *a = gpio_get_level(ENCODER_A);
        *b = gpio_get_level(ENCODER_B);
    }
    return err;
}

esp_err_t encoder_zero(void)
{
    return ready ? pcnt_unit_clear_count(unit) : ESP_ERR_INVALID_STATE;
}
