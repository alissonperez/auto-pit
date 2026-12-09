#pragma once

#include <stdbool.h>

#include "esp_err.h"

/*
 * Start the MQTT client. It connects in the background once Wi-Fi is up and
 * reconnects on its own. Publishes "online" (retained) to <prefix>/status,
 * with "offline" as the last will.
 */
esp_err_t mqtt_start(void);

bool mqtt_is_connected(void);

/*
 * Publish one current reading to <prefix>/irms. irms has the noise floor
 * removed; irms_raw is the unfiltered value, kept for calibration.
 * Dropped if not connected.
 */
void mqtt_publish_irms(double irms, double irms_raw, double offset_v, int samples);
