#include "midi_link.h"
#include "midi_protocol.h"
#include "motor_control.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define MIDI_UART UART_NUM_2
#define MIDI_RX 16
#define MIDI_TX 17
#define MIDI_CHANNEL 0 // MIDI channel 1 on the wire.
#define MIDI_STATUS_CC 119
#define POSITION_PERIOD_US 20000
#define REFRESH_PERIOD_US 500000
#define MAX_EVENTS_PER_PASS 16

static const char *TAG = "midi";
static QueueHandle_t uart_events;
static SemaphoreHandle_t rx_lock;
static midi_parser_t parser;
static portMUX_TYPE state_lock = portMUX_INITIALIZER_UNLOCKED;
static midi_link_state_t published;

static void publish(midi_link_state_t state)
{
    portENTER_CRITICAL(&state_lock);
    published = state;
    portEXIT_CRITICAL(&state_lock);
}

midi_link_state_t midi_link_state(void)
{
    portENTER_CRITICAL(&state_lock);
    midi_link_state_t copy = published;
    portEXIT_CRITICAL(&state_lock);
    return copy;
}

static uint8_t position_status(motor_state_t motor, bool position_valid)
{
    if (motor.faulted) return 127;
    if (!position_valid) return 0;
    if (motor.mode == AXIS_SETTLING) return 3;
    if (motor.running || motor.busy) return 2;
    return 1;
}

esp_err_t midi_link_enable_motion(uint32_t ticket)
{
    if (!rx_lock || !midi_link_state().initialized) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(rx_lock, portMAX_DELAY);
    esp_err_t err = uart_flush_input(MIDI_UART);
    midi_parser_reset(&parser);
    if (err == ESP_OK) err = motor_control_midi_enable(ticket);
    xSemaphoreGive(rx_lock);
    return err;
}

static void midi_task(void *argument)
{
    (void)argument;
    midi_link_state_t state = {.initialized = true};
    midi_parser_reset(&parser);
    int64_t last_position_check = -POSITION_PERIOD_US;
    int64_t last_status_send = -REFRESH_PERIOD_US;
    uint8_t last_status = 255;
    uint8_t bytes[128];

    for (;;) {
        xSemaphoreTake(rx_lock, portMAX_DELAY);
        uart_event_t event;
        bool damaged = false;
        // The ISR may refill the queue while we drain it. Always yield after a
        // bounded amount of work, even if a broken/disconnected wire produces errors.
        for (unsigned processed = 0; processed < MAX_EVENTS_PER_PASS &&
             xQueueReceive(uart_events, &event, 0) == pdTRUE; ++processed) {
            switch (event.type) {
                case UART_FIFO_OVF: ++state.fifo_overflows; break;
                case UART_BUFFER_FULL: ++state.buffer_full; break;
                case UART_FRAME_ERR: ++state.frame_errors; break;
                case UART_PARITY_ERR: ++state.parity_errors; break;
                case UART_BREAK: ++state.breaks; break;
                default: break;
            }
            if (event.type == UART_FIFO_OVF || event.type == UART_BUFFER_FULL ||
                event.type == UART_FRAME_ERR || event.type == UART_PARITY_ERR ||
                event.type == UART_BREAK) {
                ++state.uart_errors;
                damaged = true;
            }
        }
        if (damaged) {
            motor_control_midi_link_error();
            uart_flush_input(MIDI_UART);
            xQueueReset(uart_events);
            midi_parser_reset(&parser);
            state.rx_valid = false;
        }
        // Bounded, nonblocking work; motor control retains its own 2 ms timer.
        int received = uart_read_bytes(MIDI_UART, bytes, sizeof(bytes), 0);
        if (received < 0) {
            ++state.uart_errors;
            ++state.rx_read_errors;
            motor_control_midi_link_error();
            state.rx_valid = false;
            midi_parser_reset(&parser);
        }
        if (received > 0) {
            int first = received > 16 ? received - 16 : 0;
            unsigned at = 0;
            for (int i = first; i < received; ++i) {
                if (at) state.rx_preview[at++] = ' ';
                unsigned byte_value = bytes[i];
                if (byte_value >= 100) state.rx_preview[at++] = '0' + byte_value / 100;
                if (byte_value >= 10) state.rx_preview[at++] = '0' + (byte_value / 10) % 10;
                state.rx_preview[at++] = '0' + byte_value % 10;
            }
            state.rx_preview[at] = '\0';
        }
        for (int i = 0; i < received; ++i) {
            ++state.rx_bytes;
            uint8_t channel;
            uint16_t value;
            if (midi_parser_feed(&parser, bytes[i], &channel, &value)) {
                if (channel != MIDI_CHANNEL) { ++state.other_channels; continue; }
                state.rx_valid = true;
                state.rx_value = value;
                state.last_rx_us = esp_timer_get_time();
                ++state.rx_messages;
                if (motor_control_midi_target(value) == ESP_OK) ++state.motion_accepted;
                else ++state.motion_ignored;
            }
        }

        xSemaphoreGive(rx_lock);
        int64_t now = esp_timer_get_time();
        if (now - last_position_check >= POSITION_PERIOD_US) {
            last_position_check = now;
            motor_state_t motor = motor_control_state();
            uint16_t value = 0;
            bool valid = motor.encoder_ok && motor.calibrated && !motor.faulted &&
                midi_counts_to_position(motor.position_counts, motor.max_counts, &value);
            uint8_t status = position_status(motor, valid);
            bool send_position = valid && (!state.tx_valid || status != last_status || value != state.tx_value ||
                now - state.last_tx_us >= REFRESH_PERIOD_US);
            state.tx_valid = valid;
            state.status = status;

            // State precedes position so an invalidated calibration isn't mistaken for zero.
            if (status != last_status || now - last_status_send >= REFRESH_PERIOD_US) {
                uint8_t message[3] = {0xb0 | MIDI_CHANNEL, MIDI_STATUS_CC, status};
                if (uart_write_bytes(MIDI_UART, message, sizeof(message)) == (int)sizeof(message)) {
                    last_status = status;
                    last_status_send = now;
                } else {
                    ++state.uart_errors; ++state.tx_write_errors;
                    motor_control_midi_link_error();
                }
            }
            if (send_position) {
                uint8_t message[3];
                midi_encode_pitch_bend(MIDI_CHANNEL, value, message);
                if (uart_write_bytes(MIDI_UART, message, sizeof(message)) == (int)sizeof(message)) {
                    state.tx_value = value;
                    state.last_tx_us = now;
                    ++state.tx_messages;
                } else {
                    ++state.uart_errors;
                    ++state.tx_write_errors;
                    motor_control_midi_link_error();
                    state.tx_valid = false;
                }
            }
        }
        publish(state);
        const TickType_t delay = pdMS_TO_TICKS(10);
        vTaskDelay(delay ? delay : 1);
    }
}

esp_err_t midi_link_init(void)
{
    rx_lock = xSemaphoreCreateMutex();
    if (!rx_lock) return ESP_ERR_NO_MEM;
    int failed_line = midi_protocol_self_test();
    if (failed_line) {
        ESP_LOGE(TAG, "MIDI protocol self-test failed at test line %d; UART disabled.", failed_line);
        publish((midi_link_state_t){.error = ESP_FAIL});
        return ESP_FAIL;
    }
    ESP_LOGI(TAG, "MIDI protocol self-test passed.");
    const uart_config_t config = {
        .baud_rate = 31250,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    bool driver_installed = false;
    // TTL MIDI idles HIGH. An unplugged Daisy must not leave UART RX floating:
    // noise/break interrupts can otherwise flood the receive service even in Phone mode.
    // Configure the bias before connecting the pin and installing UART interrupts.
    esp_err_t error = gpio_set_pull_mode(MIDI_RX, GPIO_PULLUP_ONLY);
    if (error == ESP_OK) error = uart_param_config(MIDI_UART, &config);
    if (error == ESP_OK)
        error = uart_set_pin(MIDI_UART, MIDI_TX, MIDI_RX, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    if (error == ESP_OK) {
        error = uart_driver_install(MIDI_UART, 512, 256, 16, &uart_events, 0);
        driver_installed = error == ESP_OK;
    }
    if (error == ESP_OK) error = uart_set_rx_timeout(MIDI_UART, 2);
    if (error == ESP_OK && xTaskCreate(midi_task, "midi_link", 4096, NULL, 3, NULL) != pdPASS)
        error = ESP_ERR_NO_MEM;
    if (error != ESP_OK) {
        if (driver_installed) uart_driver_delete(MIDI_UART);
        publish((midi_link_state_t){.error = error});
        return error;
    }
    ESP_LOGI(TAG, "MIDI link: RX GPIO16 (idle-high pull-up), TX GPIO17, 31250 baud, channel 1. Wire values are encoder counts. Select MIDI mode, then send each destination once.");
    return ESP_OK;
}
