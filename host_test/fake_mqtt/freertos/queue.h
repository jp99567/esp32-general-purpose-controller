#pragma once
#include "freertos/FreeRTOS.h"
#include <cstddef>
using QueueHandle_t = void *;
QueueHandle_t xQueueCreate(unsigned, std::size_t);
int xQueueSend(QueueHandle_t, const void *, TickType_t);
int xQueueReceive(QueueHandle_t, void *, TickType_t);
int xQueueReset(QueueHandle_t);
void vQueueDelete(QueueHandle_t);
