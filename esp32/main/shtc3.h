#pragma once

#include "esp_err.h"

// Driver for the board's Sensirion SHTC3 temperature/humidity sensor.

typedef struct {
    float temperature_c;
    float humidity_pct; // relative humidity, 0-100
} shtc3_reading_t;

// Wakes the sensor, takes one measurement and puts it back to sleep.
// Returns ESP_ERR_INVALID_CRC if the data arrived corrupted.
esp_err_t shtc3_read(shtc3_reading_t *out);
