#pragma once

#include "esp_err.h"

// Turns on the e-paper panel's 3.3 V supply (AXP2101 ALDO4).
esp_err_t pmic_enable_epd_power(void);

// Turns that supply off again. The panel keeps showing its image.
esp_err_t pmic_disable_epd_power(void);
