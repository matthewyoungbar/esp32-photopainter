#pragma once

#include <stdbool.h>
#include <time.h>

#include "esp_err.h"

// Wall-clock time in the configured time zone (PhotoPainter schedule in
// menuconfig). The chip keeps time through deep sleep, but its clock drifts,
// so it is corrected over the network on every wake.

// Applies the time zone. Call once at startup.
void clock_init(void);

// Sets the clock from the NTP server. Needs a network connection.
esp_err_t clock_sync(void);

// Fills now with the local time; false if the clock has never been set.
bool clock_now(struct tm *now);
