#pragma once
#include "esp_err.h"
struct esp_netif_t {};
struct esp_netif_config_t { int unused; };
esp_err_t esp_netif_init();
esp_netif_t *esp_netif_new(const esp_netif_config_t *);
void esp_netif_destroy(esp_netif_t *);
