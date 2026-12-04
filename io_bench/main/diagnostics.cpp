#include "diagnostics.hpp"

#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>

#include "acquisition.hpp"
#include "io_manager.hpp"
#include "nvs_storage.hpp"
#include "driver/uart.h"
#include "esp_heap_caps.h"

namespace bench {
namespace {
constexpr const char *kConfig = R"({"version":1,"scan_interval_ms":100,"pins":{"D18":{"function":"digital_input","name":"in","debounce_scans":2},"D19":{"function":"digital_output","name":"out","initial_value":1},"D32":{"function":"adc","name":"a32","median_length":1,"average_length":1},"D33":{"function":"adc","name":"a33","median_length":3,"average_length":2},"D34":{"function":"adc","name":"a34","median_length":5,"average_length":3}}})";
constexpr const char *kInvalid = R"({"version":1,"scan_interval_ms":0,"pins":{}})";
io_driver::Digital digital;
io_driver::Pwm pwm;
io_driver::Adc adc;
acquisition::Acquisition inputs(digital, adc);
acquisition::IoManager io(digital, pwm, inputs);

bool read_key(char &key)
{
    const int count = uart_read_bytes(UART_NUM_0, &key, 1, portMAX_DELAY);
    if (count == 1) return true;
    std::printf("BENCH ERROR UART read: %d; stop\n", count);
    return false;
}

bool check(const char *operation, esp_err_t error)
{
    if (error == ESP_OK) return true;
    std::printf("BENCH ERROR %s: %s (%d); stop\n", operation, esp_err_to_name(error), static_cast<int>(error));
    return false;
}

std::size_t index(const char *label) { return static_cast<std::size_t>(board::lookup(label).pin - board::kPins); }

void report(const acquisition::Snapshot &s)
{
    std::printf("BENCH FLUSH scans=%llu overruns=%llu errors=%llu min_period_us=%llu max_period_us=%llu inputs=0x%08lx\n",
                static_cast<unsigned long long>(s.scans), static_cast<unsigned long long>(s.overruns),
                static_cast<unsigned long long>(s.read_errors), static_cast<unsigned long long>(s.min_period_us),
                static_cast<unsigned long long>(s.max_period_us), static_cast<unsigned long>(s.inputs));
    for (const char *label : {"D18", "D32", "D33", "D34"}) {
        const auto i = index(label);
        std::printf("BENCH VALUE %s=%u samples=%llu results=%llu\n", label, static_cast<unsigned>(s.values[i]),
                    static_cast<unsigned long long>(s.adc_samples[i]), static_cast<unsigned long long>(s.adc_results[i]));
    }
}
}

void run_acquisition()
{
    const size_t heap_before = heap_caps_get_free_size(MALLOC_CAP_8BIT);
    const auto parsed = app_config::parse(kConfig);
    if (!parsed.ok) { std::printf("BENCH ERROR configuration: %s\n", parsed.error.c_str()); return; }
    if (!check("Digital initialization", digital.initialize(parsed.config)) ||
        !check("PWM initialization", pwm.initialize(parsed.config)) ||
        !check("ADC initialization", adc.initialize(parsed.config)) ||
        !check("acquisition initialization", inputs.initialize(parsed.config)) ||
        !check("I/O manager initialization", io.initialize(parsed.config)) ||
        !check("acquisition start", inputs.start())) return;
    std::printf("BENCH READY k: period 100ms, D18 input, D19 output, D32/D33/D34 ADC\n");
    std::printf("BENCH heap_before=%u heap_after=%u; f=flush m=metrics o=delay 0/1=output\n",
                static_cast<unsigned>(heap_before), static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_8BIT)));
    for (;;) {
        char key;
        if (!read_key(key)) return;
        if (key == 'f') {
            report(io.flush());
        } else if (key == 'm') {
            report(io.flush());
            std::printf("BENCH METRICS heap_free=%u main_stack_free_min=%u acquisition_stack_free_min=%u\n",
                        static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_8BIT)),
                        static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)),
                        static_cast<unsigned>(uxTaskGetStackHighWaterMark(inputs.task_handle())));
        } else if (key == 'o') {
            inputs.inject_delay_once(35);
            std::printf("BENCH injected one 350ms task delay\n");
        } else if (key == '0' || key == '1') {
            if (!check("output write", io.write(index("D19"), key - '0'))) return;
            std::printf("BENCH output D19=%c applied\n", key);
        }
    }
}

void run_storage(char action)
{
    if (action != 'q') {
        std::printf("BENCH WARNING: %c overwrites app_cfg/config, replacing the existing stored application configuration. Press y to confirm; any other key cancels.\n", action);
        char confirm;
        if (!read_key(confirm) || confirm != 'y') { std::printf("BENCH cancelled; nothing written\n"); return; }
    }
    if (!check("NVS initialization", config_store::init_nvs_preserving())) return;
    config_store::NvsStorage storage;
    if (action == 'q') {
        std::string blob;
        const auto result = storage.read(blob, app_config::kMaxJsonBytes);
        if (result.status != config_store::Storage::ReadStatus::Ok) {
            std::printf("BENCH ERROR NVS read: status=%d code=%d\n", static_cast<int>(result.status), result.code);
            return;
        }
        std::printf("BENCH invalid bytes %s\n", blob == kInvalid ? "preserved" : "not matched");
        return;
    }
    const char *text = action == 'v' ? kConfig : kInvalid;
    if (!check("NVS write", storage.write(text)) || !check("NVS commit", storage.commit())) return;
    std::printf("BENCH stored %s configuration; reset and flash production only with authorization\n", action == 'v' ? "valid" : "invalid");
}

void run_validation()
{
    struct Check { const char *name; const char *json; const char *error; };
    const Check checks[] = {
        {"ADC2", R"({"version":1,"scan_interval_ms":10,"pins":{"D4":{"function":"adc","name":"a","median_length":1,"average_length":1}}})", "ADC2"},
        {"input-only", R"({"version":1,"scan_interval_ms":10,"pins":{"D34":{"function":"digital_output","name":"a"}}})", "input-only"},
        {"reserved", R"({"version":1,"scan_interval_ms":10,"pins":{"D2":{"function":"pwm","name":"a"}}})", "boot-strapping"},
        {"PWM pair", R"({"version":1,"scan_interval_ms":10,"pwm":{"frequency_hz":20000000,"resolution_bits":3},"pins":{}})", "cannot be achieved"},
        {"PWM ceiling", R"({"version":1,"scan_interval_ms":10,"pwm":{"frequency_hz":40000001,"resolution_bits":1},"pins":{}})", "out of range"},
        {"nine PWM", R"({"version":1,"scan_interval_ms":10,"pins":{"D4":{"function":"pwm","name":"p0"},"RX2":{"function":"pwm","name":"p1"},"TX2":{"function":"pwm","name":"p2"},"D18":{"function":"pwm","name":"p3"},"D19":{"function":"pwm","name":"p4"},"D21":{"function":"pwm","name":"p5"},"D22":{"function":"pwm","name":"p6"},"D23":{"function":"pwm","name":"p7"},"D13":{"function":"pwm","name":"p8"}}})", "PWM channel limit exceeded"},
    };
    bool ok = true;
    for (const auto &check_case : checks) {
        const auto result = app_config::parse(check_case.json);
        const bool passed = !result.ok && result.error.find(check_case.error) != std::string::npos;
        std::printf("BENCH VALIDATION %s %s\n", check_case.name, passed ? "PASS" : "FAIL");
        ok = ok && passed;
    }
    if (app_config::check_pwm_pair(40000001, 1) != app_config::PwmPairStatus::TooFast) ok = false;
    std::printf("BENCH VALIDATION %s\n", ok ? "PASS" : "FAIL");
}

}  // namespace bench
