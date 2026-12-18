#include "hibernate.h"

#include <time.h>

#include "clock.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "pmic.h"
#include "sdkconfig.h"

#define FALLBACK_SLEEP_S (24 * 60 * 60) // when the time is unknown
#define MIN_SLEEP_S 60                  // never wake again straight away

static const char *TAG = "hibernate";

// Seconds from now until the next wake time, or FALLBACK_SLEEP_S if the clock
// was never set.
static int64_t seconds_until_wake(void)
{
    struct tm wake;
    if (!clock_now(&wake)) {
        ESP_LOGW(TAG, "time unknown, sleeping 24 h");
        return FALLBACK_SLEEP_S;
    }
    const time_t now = mktime(&wake);

    wake.tm_hour = CONFIG_PHOTOPAINTER_WAKE_HOUR;
    wake.tm_min = CONFIG_PHOTOPAINTER_WAKE_MINUTE;
    wake.tm_sec = 0;
    wake.tm_isdst = -1; // let mktime work out daylight saving for that time
    time_t target = mktime(&wake);
    if (target - now < MIN_SLEEP_S) {
        wake.tm_mday++; // mktime normalises past the end of the month
        wake.tm_isdst = -1;
        target = mktime(&wake);
    }

    char text[32];
    strftime(text, sizeof(text), "%Y-%m-%d %H:%M %Z", &wake);
    ESP_LOGI(TAG, "next wake %s", text);
    return target - now;
}

void hibernate_until_next_wake(void)
{
    const int64_t seconds = seconds_until_wake();

    // The panel holds its image without power; cut its supply.
    if (pmic_disable_epd_power() != ESP_OK) {
        ESP_LOGW(TAG, "could not turn off the panel supply");
    }

    ESP_LOGI(TAG, "sleeping for %lld s", (long long)seconds);
    esp_sleep_enable_timer_wakeup((uint64_t)seconds * 1000000ULL);
    esp_deep_sleep_start();
}
