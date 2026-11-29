// Compile-time cross-check of the LEDC limits in app_config.hpp against the installed ESP-IDF v6.1.1 headers.
// Contains no code: a mismatch fails the target build (DECISIONS.md P-026 (5), V-020, V-024).

#include "app_config.hpp"

#include "driver/ledc.h"
#include "soc/soc_caps.h"

static_assert(app_config::kMaxPwmChannels == SOC_LEDC_CHANNEL_NUM, "LEDC channels per speed mode");
static_assert(app_config::kMaxPwmTimers == SOC_LEDC_TIMER_NUM, "LEDC timers per speed mode");
static_assert(app_config::kMaxPwmChannels == LEDC_CHANNEL_MAX, "LEDC_CHANNEL_MAX");
static_assert(app_config::kMaxPwmTimers == LEDC_TIMER_MAX, "LEDC_TIMER_MAX");
static_assert(app_config::kMaxPwmResolutionBits == SOC_LEDC_TIMER_BIT_WIDTH, "LEDC maximum duty resolution");
static_assert(SOC_LEDC_SUPPORT_APB_CLOCK == 1, "the APB clock is the LEDC source clock used by the plan");
