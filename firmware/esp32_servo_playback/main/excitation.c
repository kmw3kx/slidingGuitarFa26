#include "servo_channel.h"
#include "excitation.h"
#include "excitation_config.h"
#include "servo_travel.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "driver/i2c_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define SERVO_SDA EXCITATION_I2C_SDA
#define SERVO_SCL EXCITATION_I2C_SCL
#define SERVO_OE EXCITATION_OUTPUT_ENABLE
#define PCA_ADDRESS EXCITATION_I2C_ADDRESS
#define PCA_CHANNEL EXCITATION_SERVO_CHANNEL
#define PCA_PRESCALE 121
static i2c_master_bus_handle_t bus;
static i2c_master_dev_handle_t device;
static portMUX_TYPE guard = portMUX_INITIALIZER_UNLOCKED;
static excitation_state_t state;
static unsigned endpoint_a, endpoint_b;
static unsigned programmed_mask;
static uint32_t revision;
static int64_t pending_until_us;
static bool oe_ready, worker_ready;
static esp_err_t configure_pca(const char **step);

// Caller owns the state guard, or runs before the worker starts at boot.
static void record_failure(esp_err_t error, const char *stage)
{
    if (!state.failures) { state.first_error = error; state.first_error_stage = stage; }
    ++state.failures;
}

static esp_err_t write_register(uint8_t reg, uint8_t value)
{
    uint8_t bytes[2] = {reg, value};
    return i2c_master_transmit(device, bytes, sizeof(bytes), 20);
}

// Use the actual nominal prescaler period (4.88 us/tick), not an assumed 20 ms.
static uint16_t pulse_ticks(unsigned us)
{
    return (uint16_t)((us * 25U + (PCA_PRESCALE + 1U) / 2U) / (PCA_PRESCALE + 1U));
}

void excitation_stop(void)
{
    portENTER_CRITICAL(&guard);
    ++revision;
    state.enabled = false; state.pending = false; state.mode = EXCITATION_OFF;state.active_mask=0;
    if (oe_ready) gpio_set_level(SERVO_OE, 1);
    portEXIT_CRITICAL(&guard);
}

excitation_state_t excitation_state(void)
{
    portENTER_CRITICAL(&guard);
    excitation_state_t copy = state;
    portEXIT_CRITICAL(&guard);
    return copy;
}

bool excitation_healthy(void)
{
    excitation_state_t copy = excitation_state();
    return copy.mode != EXCITATION_SERVO || (copy.available && copy.error == ESP_OK && copy.enabled);
}

esp_err_t excitation_begin(excitation_mode_t mode, unsigned a_us, unsigned b_us)
{
    if (mode < EXCITATION_OFF || mode > EXCITATION_EBOW_MANUAL) return ESP_ERR_INVALID_ARG;
    if (mode == EXCITATION_SERVO && (!servo_travel_contains(servo_travel_get(), a_us) || !servo_travel_contains(servo_travel_get(), b_us) || a_us == b_us))
        return ESP_ERR_INVALID_ARG;
    portENTER_CRITICAL(&guard);
    esp_err_t err = ESP_OK;
    if (state.enabled) err = ESP_ERR_INVALID_STATE;
    else if (mode == EXCITATION_SERVO && (!state.available || state.error != ESP_OK)) err = ESP_ERR_INVALID_STATE;
    else {
        ++revision;
        state.mode = mode; state.strokes = 0;
        state.enabled = mode == EXCITATION_SERVO;
        state.pending = state.enabled;
        endpoint_a = a_us; endpoint_b = b_us; state.pulse_us = a_us;
        state.active_mask=state.enabled?(1U<<servo_channel_get()):0;
        for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)state.pulses_us[i]=i==servo_channel_get()?a_us:0;
        pending_until_us = esp_timer_get_time() + 100000;
        // First position at A during preparation; bar 1 crosses to B.
    }
    portEXIT_CRITICAL(&guard);
    return err;
}

esp_err_t excitation_bar(void)
{
    portENTER_CRITICAL(&guard);
    esp_err_t err = ESP_OK;
    if (state.mode == EXCITATION_SERVO) {
        if (!state.available || !state.enabled || state.error != ESP_OK || state.pending || (state.active_mask&(state.active_mask-1))) err = ESP_ERR_INVALID_STATE;
        else {
            state.pulse_us = state.pulse_us == endpoint_a ? endpoint_b : endpoint_a;
            for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)if(state.active_mask&(1U<<i))state.pulses_us[i]=state.pulse_us;
            ++state.strokes; ++revision; state.pending = true;
            pending_until_us = esp_timer_get_time() + 100000;
        }
    }
    portEXIT_CRITICAL(&guard);
    return err;
}

esp_err_t excitation_positions(unsigned mask,const unsigned pulses[SERVO_CHANNEL_COUNT])
{
    if(!pulses||!mask||mask>SERVO_CHANNEL_MASK)return ESP_ERR_INVALID_ARG;
    for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)if((mask&(1U<<i))&&(pulses[i]<SERVO_PULSE_MIN_US||pulses[i]>SERVO_PULSE_MAX_US))return ESP_ERR_INVALID_ARG;
    portENTER_CRITICAL(&guard);
    esp_err_t err=ESP_ERR_INVALID_STATE;
    if(state.available&&state.error==ESP_OK&&!state.pending){
        ++revision;state.mode=EXCITATION_SERVO;state.enabled=true;state.pending=true;state.active_mask=mask;
        for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)state.pulses_us[i]=(mask&(1U<<i))?pulses[i]:0;
        for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)if(mask&(1U<<i)){state.pulse_us=pulses[i];break;}
        pending_until_us=esp_timer_get_time()+100000;err=ESP_OK;
    }
    portEXIT_CRITICAL(&guard);return err;
}
esp_err_t excitation_position(unsigned pulse_us)
{
    unsigned channel=servo_channel_get(),pulses[SERVO_CHANNEL_COUNT]={0};pulses[channel]=pulse_us;
    return excitation_positions(1U<<channel,pulses);
}

esp_err_t excitation_retry(void)
{
    portENTER_CRITICAL(&guard);
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (worker_ready && oe_ready && !state.enabled && !state.pending && !state.recovering) {
        ++revision; ++state.retries;
        state.available = false; state.recovering = true; state.mode = EXCITATION_OFF;
        gpio_set_level(SERVO_OE, 1);
        err = ESP_OK;
    }
    portEXIT_CRITICAL(&guard);
    return err;
}

static void service_once(void)
{
    if (excitation_state().recovering) {
        const char *step = "reconnect";
        esp_err_t err = configure_pca(&step);
        portENTER_CRITICAL(&guard);
        state.error = err; state.error_stage = err == ESP_OK ? "none" : step;
        state.available = err == ESP_OK; state.recovering = false;
        state.enabled = state.pending = false; state.mode = EXCITATION_OFF;
        if (err != ESP_OK) record_failure(err, step);
        gpio_set_level(SERVO_OE, 1);
        portEXIT_CRITICAL(&guard);
        return;
    }
    portENTER_CRITICAL(&guard);
    bool pending = state.enabled && state.pending;
    if (pending && esp_timer_get_time() > pending_until_us) {
        state.error_stage = "command deadline"; record_failure(ESP_ERR_TIMEOUT, state.error_stage);
        state.error = ESP_ERR_TIMEOUT; state.available = false; state.enabled = false; state.pending = false;
        gpio_set_level(SERVO_OE, 1); pending = false;
    }
    unsigned mask=state.active_mask,pulses[SERVO_CHANNEL_COUNT];
    for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)pulses[i]=state.pulses_us[i];
    uint32_t request_revision = revision;
    int64_t deadline = pending_until_us;
    // Keep OE low during updates to the same active outputs. Toggling it here
    // truncates an in-progress servo pulse. MODE2 OCH=0 latches the register
    // update at I2C STOP; the PCA handles PWM timing without output blanking.
    // Gate a channel-set change until inactive channels have been cleared.
    // First enable/restart already has OE high from initialization or Stop.
    if (pending && mask != programmed_mask) gpio_set_level(SERVO_OE, 1);
    portEXIT_CRITICAL(&guard);
    if (!pending) return;
    uint8_t bytes[1+4*SERVO_CHANNEL_COUNT]={0x06};unsigned size=sizeof(bytes);
    if(mask==programmed_mask&&!(mask&(mask-1))){
        unsigned channel=0;while(!(mask&(1U<<channel)))channel++;
        uint16_t ticks=pulse_ticks(pulses[channel]);
        bytes[0]=0x06+4*channel;bytes[3]=ticks&0xff;bytes[4]=(ticks>>8)&0x0f;size=5;
    }else{
        // All selected positions latch in the same I2C transaction. Clear others.
        for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++){
            if(mask&(1U<<i)){uint16_t ticks=pulse_ticks(pulses[i]);bytes[3+4*i]=ticks&0xff;bytes[4+4*i]=(ticks>>8)&0x0f;}
            else bytes[4+4*i]=0x10;
        }
    }
    esp_err_t err=i2c_master_transmit(device,bytes,size,20);
    programmed_mask=err==ESP_OK?mask:0;
    portENTER_CRITICAL(&guard);
    if (err == ESP_OK && esp_timer_get_time() > deadline) err = ESP_ERR_TIMEOUT;
    if (err != ESP_OK) {
        state.error = err; state.error_stage = "PWM write"; record_failure(err, state.error_stage);
        state.available = false; state.enabled = false; state.pending = false;
        gpio_set_level(SERVO_OE, 1);
    } else if (request_revision == revision && state.enabled) {
        state.pending = false;
        gpio_set_level(SERVO_OE, 0);
    }
    // A Stop during I2C invalidates this write: it cannot re-enable OE afterward.
    portEXIT_CRITICAL(&guard);
}

static void excitation_task(void *argument)
{
    (void)argument;
    for (;;) { service_once(); vTaskDelay(pdMS_TO_TICKS(5) > 0 ? pdMS_TO_TICKS(5) : 1); }
}

static esp_err_t configure_pca(const char **step)
{
    // Only startup or the single servo worker owns I2C setup. No motion is queued.
    gpio_set_level(SERVO_OE, 1);
    programmed_mask=0;
    esp_err_t err = ESP_OK;
    const i2c_master_bus_config_t config = {
        .i2c_port = I2C_NUM_0, .sda_io_num = SERVO_SDA, .scl_io_num = SERVO_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT, .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    *step = "I2C bus setup";
    if (!bus) err = i2c_new_master_bus(&config, &bus);
    if (err == ESP_OK) { *step = "I2C bus reset"; err = i2c_master_bus_reset(bus); }
    const i2c_device_config_t chip = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = PCA_ADDRESS, .scl_speed_hz = 100000,
    };
    if (err == ESP_OK && !device) { *step = "I2C device setup"; err = i2c_master_bus_add_device(bus, &chip, &device); }
    if (err == ESP_OK) { *step = "PCA sleep register"; err = write_register(0x00, 0x30); }
    if (err == ESP_OK) { *step = "PCA output mode"; err = write_register(0x01, 0x04); }
    if (err == ESP_OK) { *step = "PCA frequency"; err = write_register(0xfe, PCA_PRESCALE); }
    if (err == ESP_OK) {
        *step = "PCA all outputs off";
        uint8_t off[5] = {0xfa, 0, 0, 0, 0x10};
        err = i2c_master_transmit(device, off, sizeof(off), 20);
    }
    if (err == ESP_OK) { *step = "PCA wake"; err = write_register(0x00, 0x20); }
    if (err == ESP_OK) {
        vTaskDelay(pdMS_TO_TICKS(2) + 1);
        *step = "PCA restart"; err = write_register(0x00, 0xa0);
    }
    if (err != ESP_OK) {
        if (device) { i2c_master_bus_rm_device(device); device = NULL; }
        if (bus) { i2c_del_master_bus(bus); bus = NULL; }
    }
    return err;
}

esp_err_t excitation_init(void)
{
    // External OE pull-up holds outputs disabled during reset/before this code.
    esp_err_t err = gpio_set_level(SERVO_OE, 1);
    const gpio_config_t pins = {.pin_bit_mask = 1ULL << SERVO_OE, .mode = GPIO_MODE_OUTPUT};
    if (err == ESP_OK) err = gpio_config(&pins);
    state.error_stage = "OE GPIO setup";
    if (err != ESP_OK) { state.error = err; record_failure(err, state.error_stage); return err; }
    oe_ready = true;
    const char *step = "startup";
    // Bound startup retries; let the logic rail settle without enabling outputs.
    for (unsigned attempt = 0; attempt < 3; ++attempt) {
        if (attempt) vTaskDelay(pdMS_TO_TICKS(50) + 1);
        err = configure_pca(&step);
        if (err == ESP_OK) break;
        record_failure(err, step);
    }
    state.error = err; state.error_stage = err == ESP_OK ? "none" : step;
    state.available = err == ESP_OK;
    // Keep the worker available after an initial NACK so the page can reconnect.
    worker_ready = xTaskCreate(excitation_task, "servo", 3072, NULL, 2, NULL) == pdPASS;
    if (!worker_ready) {
        state.error = err = ESP_ERR_NO_MEM; state.error_stage = "servo worker";
        state.available = false; record_failure(err, state.error_stage);
    }
    return err;
}
