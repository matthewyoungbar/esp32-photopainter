#include "clock.h"

#include <stdlib.h>
#include <sys/time.h>

#include "esp_check.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "sdkconfig.h"

#define SYNC_TIMEOUT_MS 10000
#define EARLIEST_VALID_YEAR 2025 // an unset clock starts in 1970

static const char *TAG = "clock";

void clock_init(void)
{
    setenv("TZ", CONFIG_PHOTOPAINTER_TIMEZONE, 1);
    tzset();
}

esp_err_t clock_sync(void)
{
    esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG(CONFIG_PHOTOPAINTER_NTP_SERVER);
    ESP_RETURN_ON_ERROR(esp_netif_sntp_init(&cfg), TAG, "start SNTP");
    const esp_err_t err = esp_netif_sntp_sync_wait(pdMS_TO_TICKS(SYNC_TIMEOUT_MS));
    esp_netif_sntp_deinit();
    ESP_RETURN_ON_ERROR(err, TAG, "no answer from %s", CONFIG_PHOTOPAINTER_NTP_SERVER);

    struct tm now;
    clock_now(&now);
    char text[32];
    strftime(text, sizeof(text), "%Y-%m-%d %H:%M:%S %Z", &now);
    ESP_LOGI(TAG, "time is %s", text);
    return ESP_OK;
}

bool clock_now(struct tm *now)
{
    const time_t t = time(NULL);
    localtime_r(&t, now);
    return now->tm_year + 1900 >= EARLIEST_VALID_YEAR;
}
