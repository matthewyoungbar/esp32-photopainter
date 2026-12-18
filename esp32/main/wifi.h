#pragma once

#include "esp_err.h"

// Wi-Fi station mode, using credentials stored in NVS (namespace "wifi",
// string keys "ssid" and "password"). They are written once over USB with
// esp32/flash_wifi.sh, and survive firmware updates. nvs_flash_init() must
// have been called first.

// Connects and waits for an IP address. Returns ESP_ERR_NVS_NOT_FOUND when no
// credentials are stored, ESP_ERR_TIMEOUT when the network can't be joined.
esp_err_t wifi_connect(void);

// Disconnects and releases the Wi-Fi driver.
void wifi_disconnect(void);
