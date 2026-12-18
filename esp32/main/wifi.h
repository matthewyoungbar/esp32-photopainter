#pragma once

#include "esp_err.h"

// Wi-Fi station mode, using credentials stored in NVS (namespace "wifi").
// Up to 8 networks: string keys "ssid0".."ssid7" with matching
// "password0".."password7", plus a plain "ssid"/"password" pair. A missing
// password means an open network. They are written over USB with
// esp32/flash_wifi.sh, and survive firmware updates. nvs_flash_init() must
// have been called first.

// Scans, then joins the known network with the strongest signal, falling back
// to the next strongest if that fails, and waits for an IP address. Networks
// that hide their name don't appear in the scan and are never tried.
// Returns ESP_ERR_NVS_NOT_FOUND when no credentials are stored,
// ESP_ERR_TIMEOUT when no known network can be joined.
esp_err_t wifi_connect(void);

// Disconnects and releases the Wi-Fi driver.
void wifi_disconnect(void);
