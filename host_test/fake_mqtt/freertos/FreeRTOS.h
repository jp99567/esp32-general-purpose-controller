#pragma once
#include <cstdint>
using TickType_t = uint32_t;
using portMUX_TYPE = int;
using TaskHandle_t = void *;
using SemaphoreHandle_t = void *;
struct StaticSemaphore_t { int unused; };
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(mux) ((void)(mux))
#define portEXIT_CRITICAL(mux) ((void)(mux))
#define taskENTER_CRITICAL(mux) ((void)(mux))
#define taskEXIT_CRITICAL(mux) ((void)(mux))
#define pdTRUE 1
#define pdPASS 1
#define pdMS_TO_TICKS(ms) (ms)
#define portMAX_DELAY UINT32_MAX
