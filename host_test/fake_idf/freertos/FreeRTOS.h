#pragma once
#include <stdint.h>
typedef struct { int unused; } StaticSemaphore_t;
typedef void *SemaphoreHandle_t;
#define pdTRUE 1
#define portMAX_DELAY UINT32_MAX
