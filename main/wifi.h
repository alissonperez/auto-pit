#pragma once

#include <stdbool.h>

#include "esp_err.h"

/*
 * Start Wi-Fi in station mode with the credentials from dados-acesso-wifi.txt.
 * Returns right away; the connection runs in the background and reconnects
 * on its own when the link drops.
 */
esp_err_t wifi_start(void);

/* True while the station has an IP address. */
bool wifi_is_connected(void);
