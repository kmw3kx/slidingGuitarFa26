#ifndef SG_TEST_TESTS_EXCITATION_FAKES_DRIVER_I2C_MASTER_H
#define SG_TEST_TESTS_EXCITATION_FAKES_DRIVER_I2C_MASTER_H
#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"
typedef void *i2c_master_bus_handle_t;
typedef void *i2c_master_dev_handle_t;
#define I2C_NUM_0 0
#define I2C_CLK_SRC_DEFAULT 0
#define I2C_ADDR_BIT_LEN_7 0
typedef struct { int i2c_port, sda_io_num, scl_io_num, clk_source, glitch_ignore_cnt; struct { unsigned enable_internal_pullup; } flags; } i2c_master_bus_config_t;
typedef struct { int dev_addr_length, device_address, scl_speed_hz; } i2c_device_config_t;
static i2c_master_bus_config_t fake_i2c_config;
static inline esp_err_t i2c_new_master_bus(const i2c_master_bus_config_t *c, i2c_master_bus_handle_t *p) {
    fake_i2c_config = *c;
    *p = (void *)1;
    return ESP_OK;
}
static inline esp_err_t i2c_master_bus_add_device(i2c_master_bus_handle_t b, const i2c_device_config_t *c, i2c_master_dev_handle_t *p) { (void)b; (void)c; *p=(void *)1; return ESP_OK; }
static inline esp_err_t i2c_master_bus_rm_device(i2c_master_dev_handle_t p) { (void)p; return ESP_OK; }
static inline esp_err_t i2c_del_master_bus(i2c_master_bus_handle_t p) { (void)p; return ESP_OK; }
static inline esp_err_t i2c_master_bus_reset(i2c_master_bus_handle_t p) { (void)p; return ESP_OK; }
esp_err_t i2c_master_transmit(i2c_master_dev_handle_t device, const uint8_t *bytes, size_t count, int timeout);

#endif
