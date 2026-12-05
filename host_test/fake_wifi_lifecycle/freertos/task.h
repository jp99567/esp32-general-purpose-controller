#pragma once
#include "freertos/FreeRTOS.h"
using TaskFunction_t = void (*)(void *);
int xTaskCreate(TaskFunction_t, const char *, uint32_t, void *, unsigned, TaskHandle_t *);
TickType_t xTaskGetTickCount();
uint32_t ulTaskNotifyTake(int, TickType_t);
void xTaskNotifyGive(TaskHandle_t);
void vTaskDelete(TaskHandle_t);
