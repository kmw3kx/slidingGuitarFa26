#ifndef SG_TEST_TESTS_SERVICE_FAKES_DRIVER_UART_H
#define SG_TEST_TESTS_SERVICE_FAKES_DRIVER_UART_H
#include "esp_err.h"
#include "freertos/queue.h"
#define UART_NUM_2 2
#define UART_DATA_8_BITS 8
#define UART_PARITY_DISABLE 0
#define UART_STOP_BITS_1 1
#define UART_HW_FLOWCTRL_DISABLE 0
#define UART_SCLK_DEFAULT 1
#define UART_PIN_NO_CHANGE -1
#define UART_DATA 1
#define UART_FIFO_OVF 2
#define UART_BUFFER_FULL 3
#define UART_FRAME_ERR 4
#define UART_PARITY_ERR 5
#define UART_BREAK 6
typedef struct {int type;} uart_event_t;
typedef struct {int baud_rate,data_bits,parity,stop_bits,flow_ctrl,source_clk;} uart_config_t;
esp_err_t uart_param_config(int, const uart_config_t *);
esp_err_t uart_set_pin(int,int,int,int,int);
esp_err_t uart_driver_install(int,int,int,int,QueueHandle_t *,int);
esp_err_t uart_driver_delete(int);
esp_err_t uart_set_rx_timeout(int,int);
esp_err_t uart_flush_input(int);
int uart_read_bytes(int,void *,unsigned,unsigned);
int uart_write_bytes(int,const void *,unsigned);

#endif
