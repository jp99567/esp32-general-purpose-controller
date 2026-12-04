#pragma once
#include "freertos/FreeRTOS.h"
typedef void *TaskHandle_t;
typedef void (*TaskFunction_t)(void *);
int xTaskCreate(TaskFunction_t, const char *, uint32_t, void *, unsigned, TaskHandle_t *);
TickType_t xTaskGetTickCount();
int xTaskDelayUntil(TickType_t *, TickType_t);
void vTaskDelay(TickType_t);
void vTaskDelete(TaskHandle_t);
unsigned uxTaskGetStackHighWaterMark(TaskHandle_t);
