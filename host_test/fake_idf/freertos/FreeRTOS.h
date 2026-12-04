#pragma once
#include <stdint.h>
typedef struct { int unused; } StaticSemaphore_t;
typedef void *SemaphoreHandle_t;
typedef uint32_t TickType_t;
typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0
#define taskENTER_CRITICAL(mux) ((void)(mux))
#define taskEXIT_CRITICAL(mux) ((void)(mux))
#define CONFIG_FREERTOS_HZ 100
#define pdPASS 1
#define pdMS_TO_TICKS(ms) ((ms) / 10)
#define pdTRUE 1
#define portMAX_DELAY UINT32_MAX
