#include <cstdio>
#include <initializer_list>

#include "app_config.hpp"
#include "adc.hpp"
#include "cases.hpp"
#include "digital.hpp"
#include "diagnostics.hpp"
#include "driver/uart.h"
#include "pwm.hpp"

namespace {
io_driver::Digital digital;
io_driver::Pwm pwm;
io_driver::Adc adc;

bool read_key(char &key)
{
    const int count = uart_read_bytes(UART_NUM_0, &key, 1, portMAX_DELAY);
    if (count != 1) {
        std::printf("BENCH ERROR UART read: %d; stop, power off before rewiring\n", count);
        return false;
    }
    return true;
}

bool pin_index(const char *label, board::Function function, const app_config::Configuration &config, std::size_t &index)
{
    const auto found = board::lookup(label);
    if (found.status != board::Status::Ok) return false;
    index = static_cast<std::size_t>(found.pin - board::kPins);
    return config.pins[index].used && config.pins[index].function == function;
}

bool check(const char *operation, esp_err_t error)
{
    if (error == ESP_OK) return true;
    std::printf("BENCH ERROR %s: %s (%d); stop, power off before rewiring\n",
                operation, esp_err_to_name(error), static_cast<int>(error));
    return false;
}
}

extern "C" void app_main()
{
    if (!check("UART initialization", uart_driver_install(UART_NUM_0, 256, 0, 0, nullptr, 0))) return;
    std::printf("BENCH Select one case (single key; reset to choose again):\n");
    for (const auto &item : bench::kCases) std::printf("  %c: %s\n", item.key, item.description);
    std::printf("  k: acquisition diagnostics\n  t: configuration validation\n  v/w: overwrite app config (confirmation required)\n  q: check invalid app config preserved\n");
    const bench::Case *selected = nullptr;
    while (!selected) {
        char key;
        if (!read_key(key)) return;
        if (key == 'k') { bench::run_acquisition(); return; }
        if (key == 't') { bench::run_validation(); return; }
        if (key == 'v' || key == 'w' || key == 'q') { bench::run_storage(key); return; }
        selected = bench::find_case(key);
        if (!selected && key != '\r' && key != '\n') std::printf("BENCH unknown case: %c\n", key);
    }
    std::printf("BENCH selected %c: %s\n", selected->key, selected->description);

    const auto parsed = app_config::parse(selected->json);
    if (!parsed.ok) {
        std::printf("BENCH ERROR configuration: %s; stop\n", parsed.error.c_str());
        return;
    }
    std::size_t input_index = 0;
    std::size_t pwm_index = 0;
    if ((selected->input && !pin_index(selected->input, board::Function::DigitalInput, parsed.config, input_index)) ||
        (selected->pwm && !pin_index(selected->pwm, board::Function::Pwm, parsed.config, pwm_index))) {
        std::printf("BENCH ERROR case pin mismatch; stop\n");
        return;
    }
    if (!check("Digital initialization", digital.initialize(parsed.config))) return;
    if (!check("PWM initialization", pwm.initialize(parsed.config))) return;
    if (!check("ADC initialization", adc.initialize(parsed.config))) return;
    std::printf("BENCH READY %c: %s\n", selected->key, selected->description);
    if (selected->input) std::printf("BENCH press r to read %s (raw GPIO level)\n", selected->input);
    if (selected->adc) std::printf("BENCH press r to read configured ADC inputs (raw 12-bit)\n");
    if (selected->pwm) {
        std::printf("BENCH press u for %s duty %u; x attempts rejected duty %u\n",
                    selected->pwm, static_cast<unsigned>(selected->update), static_cast<unsigned>(selected->invalid));
    }
    for (;;) {
        char key;
        if (!read_key(key)) return;
        if (key == 'r' && selected->adc) {
            for (const char *label : {"D32", "D33", "D34"}) {
                const auto found = board::lookup(label);
                const auto pos = static_cast<std::size_t>(found.pin - board::kPins);
                if (!parsed.config.pins[pos].used || parsed.config.pins[pos].function != board::Function::Adc) continue;
                std::size_t index = 0;
                if (!pin_index(label, board::Function::Adc, parsed.config, index)) {
                    std::printf("BENCH ERROR ADC case pin mismatch; stop\n");
                    return;
                }
                uint16_t sample = 0;
                if (!check("ADC read", adc.read(index, sample))) return;
                std::printf("BENCH ADC %s = %u\n", label, static_cast<unsigned>(sample));
            }
        } else if (key == 'r' && selected->input) {
            bool level = false;
            if (!check("Digital read", digital.read(input_index, level))) return;
            std::printf("BENCH INPUT %s = %d\n", selected->input, level ? 1 : 0);
        } else if (key == 'u' && selected->pwm) {
            if (!check("PWM write", pwm.write(pwm_index, selected->update))) return;
            std::printf("BENCH PWM %s duty %u applied\n", selected->pwm, static_cast<unsigned>(selected->update));
        } else if (key == 'x' && selected->pwm) {
            const esp_err_t err = pwm.write(pwm_index, selected->invalid);
            if (err != ESP_ERR_INVALID_ARG) {
                std::printf("BENCH ERROR expected invalid duty rejection, got %s (%d)\n",
                            esp_err_to_name(err), static_cast<int>(err));
                return;
            }
            std::printf("BENCH PWM %s duty %u rejected: ESP_ERR_INVALID_ARG\n",
                        selected->pwm, static_cast<unsigned>(selected->invalid));
        }
    }
}
