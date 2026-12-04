#pragma once
#include "esp_err.h"
struct esp_console_repl_t {};
struct esp_console_repl_config_t { int unused; };
#define ESP_CONSOLE_REPL_CONFIG_DEFAULT() esp_console_repl_config_t{}
esp_err_t esp_console_new_repl_stdio(const esp_console_repl_config_t *, esp_console_repl_t **);
esp_err_t esp_console_register_help_command();
esp_err_t esp_console_start_repl(esp_console_repl_t *);
