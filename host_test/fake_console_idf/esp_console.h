#pragma once
#include "esp_err.h"
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef int (*esp_console_cmd_func_t)(int, char **);
typedef struct { size_t max_cmdline_length; size_t max_cmdline_args; } esp_console_config_t;
#define ESP_CONSOLE_CONFIG_DEFAULT() esp_console_config_t{256, 32}
typedef struct {
    const char *command;
    const char *help;
    esp_console_cmd_func_t func;
} esp_console_cmd_t;
esp_err_t esp_console_init(const esp_console_config_t *);
esp_err_t esp_console_cmd_register(const esp_console_cmd_t *);
esp_err_t esp_console_run(const char *, int *);
size_t esp_console_split_argv(char *, char **, size_t);
#ifdef __cplusplus
}
#endif
