// Compile-time cross-check of board.hpp against the installed ESP-IDF v6.1.1 SoC headers.
// Contains no code: a mismatch fails the target build. Boot-strap flags cannot be checked here
// (the SDK has no machine-readable strapping list); see DECISIONS.md V-017.

#include "board.hpp"

#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "soc/adc_channel.h"
#include "soc/soc_caps.h"
#include "soc/uart_pins.h"

namespace {

constexpr int sdk_adc1_channel(int gpio)
{
    switch (gpio) {
    case 36: return ADC1_GPIO36_CHANNEL;
    case 37: return ADC1_GPIO37_CHANNEL;
    case 38: return ADC1_GPIO38_CHANNEL;
    case 39: return ADC1_GPIO39_CHANNEL;
    case 32: return ADC1_GPIO32_CHANNEL;
    case 33: return ADC1_GPIO33_CHANNEL;
    case 34: return ADC1_GPIO34_CHANNEL;
    case 35: return ADC1_GPIO35_CHANNEL;
    default: return -1;
    }
}

constexpr bool sdk_is_adc2(int gpio)
{
    switch (gpio) {
    case 4: return ADC2_GPIO4_CHANNEL >= 0;
    case 0: return ADC2_GPIO0_CHANNEL >= 0;
    case 2: return ADC2_GPIO2_CHANNEL >= 0;
    case 15: return ADC2_GPIO15_CHANNEL >= 0;
    case 13: return ADC2_GPIO13_CHANNEL >= 0;
    case 12: return ADC2_GPIO12_CHANNEL >= 0;
    case 14: return ADC2_GPIO14_CHANNEL >= 0;
    case 27: return ADC2_GPIO27_CHANNEL >= 0;
    case 25: return ADC2_GPIO25_CHANNEL >= 0;
    case 26: return ADC2_GPIO26_CHANNEL >= 0;
    default: return false;
    }
}

template <typename Predicate>
constexpr bool all_pins(Predicate predicate)
{
    for (const board::Pin& pin : board::kPins) {
        if (!predicate(pin)) {
            return false;
        }
    }
    return true;
}

static_assert(board::check_table(board::kPins, board::kNonConfigurable) == board::TableError::Ok,
              "board table is inconsistent");

static_assert(board::kGpioMax == SOC_GPIO_IN_RANGE_MAX);
static_assert(board::kAdc1ChannelCount == SOC_ADC_CHANNEL_NUM(0));

// gpio_num_t and adc_channel_t enumerators equal the plain numbers stored in the table.
static_assert(GPIO_NUM_1 == 1 && GPIO_NUM_5 == 5 && GPIO_NUM_12 == 12 && GPIO_NUM_23 == 23 &&
              GPIO_NUM_25 == 25 && GPIO_NUM_27 == 27 && GPIO_NUM_32 == 32 && GPIO_NUM_39 == 39);
static_assert(ADC_CHANNEL_0 == 0 && ADC_CHANNEL_3 == 3 && ADC_CHANNEL_7 == 7);

static_assert(all_pins([](const board::Pin& p) { return GPIO_IS_VALID_GPIO(p.gpio); }),
              "table GPIO is not a valid ESP32 GPIO");
static_assert(all_pins([](const board::Pin& p) { return p.input_only == !GPIO_IS_VALID_OUTPUT_GPIO(p.gpio); }),
              "input_only differs from the SDK output-capable GPIO mask");
// Docs: gpio/esp32.inc "GPIO34-39 can only be set as input mode and do not have ... pullup or pulldown".
static_assert(all_pins([](const board::Pin& p) { return p.no_internal_pull == p.input_only; }),
              "no_internal_pull differs from input_only");
static_assert(all_pins([](const board::Pin& p) {
                  return p.console == (p.gpio == U0TXD_GPIO_NUM || p.gpio == U0RXD_GPIO_NUM);
              }),
              "console flag differs from the UART0 pins");
static_assert(all_pins([](const board::Pin& p) { return p.adc1_channel == sdk_adc1_channel(p.gpio); }),
              "ADC1 channel differs from soc/adc_channel.h");
static_assert(all_pins([](const board::Pin& p) { return p.adc2 == sdk_is_adc2(p.gpio); }),
              "ADC2 flag differs from soc/adc_channel.h");

}  // namespace
