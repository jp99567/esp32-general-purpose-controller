#pragma once
#include "freertos/FreeRTOS.h"
typedef void *QueueHandle_t;
unsigned uxQueueMessagesWaiting(QueueHandle_t);
int xQueueReceive(QueueHandle_t, void *, TickType_t);
int xQueueReset(QueueHandle_t);
