#include "unity.h"
#include "adc.hpp"
#include "esp_adc/adc_oneshot.h"

struct adc_oneshot_unit_ctx_t {};
namespace {
adc_oneshot_unit_ctx_t fake_unit;
int creates, configs, deletes, reads, fail_create, fail_config, fail_read, raw;
adc_atten_t attenuations[8];
std::size_t index(const char *label) { return static_cast<std::size_t>(board::lookup(label).pin - board::kPins); }
}
esp_err_t adc_oneshot_new_unit(const adc_oneshot_unit_init_cfg_t *cfg, adc_oneshot_unit_handle_t *out)
{
    ++creates;
    TEST_ASSERT_EQUAL_INT(ADC_UNIT_1, cfg->unit_id);
    TEST_ASSERT_EQUAL_INT(ADC_ULP_MODE_DISABLE, cfg->ulp_mode);
    if (fail_create) return fail_create;
    *out = &fake_unit;
    return ESP_OK;
}
esp_err_t adc_oneshot_config_channel(adc_oneshot_unit_handle_t handle, adc_channel_t channel, const adc_oneshot_chan_cfg_t *cfg)
{
    TEST_ASSERT_EQUAL_PTR(&fake_unit, handle);
    TEST_ASSERT_EQUAL_INT(ADC_BITWIDTH_12, cfg->bitwidth);
    attenuations[channel] = cfg->atten;
    ++configs;
    return fail_config;
}
esp_err_t adc_oneshot_read(adc_oneshot_unit_handle_t, adc_channel_t, int *out)
{
    ++reads;
    *out = raw;
    return fail_read;
}
esp_err_t adc_oneshot_del_unit(adc_oneshot_unit_handle_t) { ++deletes; return ESP_OK; }
extern "C" void setUp(void) { creates = configs = deletes = reads = fail_create = fail_config = fail_read = raw = 0; }
extern "C" void tearDown(void) {}

static void test_channels_and_read_errors()
{
    app_config::Configuration config;
    auto &a = config.pins[index("D32")]; a.used = true; a.function = board::Function::Adc; a.attenuation = app_config::AdcAttenuation::Db0;
    auto &b = config.pins[index("D33")]; b.used = true; b.function = board::Function::Adc; b.attenuation = app_config::AdcAttenuation::Db6;
    auto &c = config.pins[index("D34")]; c.used = true; c.function = board::Function::Adc; c.attenuation = app_config::AdcAttenuation::Db2_5;
    auto &d = config.pins[index("D35")]; d.used = true; d.function = board::Function::Adc;
    io_driver::Adc adc;
    uint16_t sample = 99;
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_STATE, adc.read(index("D32"), sample));
    TEST_ASSERT_EQUAL_INT(ESP_OK, adc.initialize(config));
    TEST_ASSERT_EQUAL_INT(1, creates);
    TEST_ASSERT_EQUAL_INT(4, configs);
    TEST_ASSERT_EQUAL_INT(ADC_ATTEN_DB_0, attenuations[4]);
    TEST_ASSERT_EQUAL_INT(ADC_ATTEN_DB_6, attenuations[5]);
    TEST_ASSERT_EQUAL_INT(ADC_ATTEN_DB_2_5, attenuations[6]);
    TEST_ASSERT_EQUAL_INT(ADC_ATTEN_DB_12, attenuations[7]);
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_STATE, adc.initialize(config));
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, adc.read(index("D18"), sample));
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, adc.read(app_config::kPinCount, sample));
    raw = 4095;
    TEST_ASSERT_EQUAL_INT(ESP_OK, adc.read(index("D32"), sample));
    TEST_ASSERT_EQUAL_UINT16(4095, sample);
    fail_read = 77; raw = 0;
    TEST_ASSERT_EQUAL_INT(77, adc.read(index("D32"), sample));
    TEST_ASSERT_EQUAL_UINT16(4095, sample);
    fail_read = 0; raw = 4096;
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_STATE, adc.read(index("D32"), sample));
    TEST_ASSERT_EQUAL_UINT16(4095, sample);
    raw = -1;
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_STATE, adc.read(index("D32"), sample));
    TEST_ASSERT_EQUAL_UINT16(4095, sample);
    TEST_ASSERT_EQUAL_INT(ESP_OK, adc.close());
    TEST_ASSERT_EQUAL_INT(1, deletes);
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_STATE, adc.read(index("D32"), sample));
}

static void test_initialization_failures_and_empty()
{
    app_config::Configuration config;
    io_driver::Adc empty;
    TEST_ASSERT_EQUAL_INT(ESP_OK, empty.initialize(config));
    TEST_ASSERT_EQUAL_INT(0, creates);
    TEST_ASSERT_EQUAL_INT(ESP_OK, empty.close());
    auto &p = config.pins[index("D4")]; p.used = true; p.function = board::Function::Adc;
    io_driver::Adc invalid;
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, invalid.initialize(config));
    TEST_ASSERT_EQUAL_INT(0, creates);
    p.used = false;
    auto &valid = config.pins[index("D34")]; valid.used = true; valid.function = board::Function::Adc;
    valid.attenuation = static_cast<app_config::AdcAttenuation>(99);
    io_driver::Adc invalid_atten;
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, invalid_atten.initialize(config));
    valid.attenuation = app_config::AdcAttenuation::Db12;
    fail_create = 77;
    io_driver::Adc create_error;
    TEST_ASSERT_EQUAL_INT(77, create_error.initialize(config));
    fail_create = 0; fail_config = 78;
    io_driver::Adc channel_error;
    TEST_ASSERT_EQUAL_INT(78, channel_error.initialize(config));
    TEST_ASSERT_EQUAL_INT(1, deletes);
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_channels_and_read_errors);
    RUN_TEST(test_initialization_failures_and_empty);
    return UNITY_END();
}
