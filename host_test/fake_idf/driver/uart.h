#pragma once
#include <stdint.h>
#include "esp_err.h"
typedef enum { UART_NUM_0 } uart_port_t;
esp_err_t uart_driver_install(uart_port_t, int, int, int, void *, int);
int uart_read_bytes(uart_port_t, void *, uint32_t, uint32_t);
