#pragma once

#include "driver/i2c_master.h"
#include "esp_err.h"

// The board's shared I2C bus (SDA GPIO47, SCL GPIO48): the AXP2101 power chip
// and the SHTC3 temperature/humidity sensor both live on it.

// Returns the bus, creating it on first use.
esp_err_t board_i2c_bus(i2c_master_bus_handle_t *bus);

// Adds a 100 kHz, 7-bit-address device to the bus.
esp_err_t board_i2c_add_device(uint16_t address, i2c_master_dev_handle_t *dev);
