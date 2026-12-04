#pragma once
#include "esp_err.h"
#include "freertos/queue.h"
#include <stddef.h>
#include <stdint.h>
typedef int uart_port_t;
enum uart_event_type_t { UART_DATA, UART_FIFO_OVF, UART_BUFFER_FULL, UART_BREAK, UART_FRAME_ERR, UART_PARITY_ERR };
struct uart_event_t { uart_event_type_t type; size_t size; bool timeout_flag; };
struct uart_config_t { int baud_rate, data_bits, parity, stop_bits, flow_ctrl, source_clk; };
#define UART_DATA_8_BITS 0
#define UART_PARITY_DISABLE 0
#define UART_STOP_BITS_1 0
#define UART_HW_FLOWCTRL_DISABLE 0
#define UART_SCLK_REF_TICK 0
esp_err_t uart_param_config(uart_port_t, const uart_config_t *);
esp_err_t uart_driver_install(uart_port_t, int, int, int, QueueHandle_t *, int);
esp_err_t uart_flush_input(uart_port_t);
int uart_read_bytes(uart_port_t, void *, uint32_t, uint32_t);
