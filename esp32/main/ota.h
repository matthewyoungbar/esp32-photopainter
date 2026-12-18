#pragma once

#include <stdbool.h>

#include "esp_err.h"

// Over-the-air firmware updates from the latest GitHub release
// (CONFIG_PHOTOPAINTER_OTA_URL), built by .github/workflows/firmware-release.yml.

// Call once per boot, after the app has checked that it works. On the first
// boot of a freshly installed update this either keeps the update (healthy)
// or rolls back to the previous firmware and reboots (not healthy). On any
// other boot it does nothing.
void ota_confirm_boot(bool healthy);

// Downloads the latest release and reboots into it if its version differs
// from the running one. Returns (without rebooting) when already up to date,
// when the latest release was previously rolled back, when auto-update is
// disabled in menuconfig, or on error. Needs a network connection.
esp_err_t ota_update_if_available(void);
