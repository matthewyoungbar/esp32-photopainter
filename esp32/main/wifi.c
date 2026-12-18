#include "wifi.h"

#include <stdlib.h>
#include <string.h>

#include "esp_check.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "nvs.h"

static const char *TAG = "wifi";

#define CONNECT_TIMEOUT_MS 20000
#define MAX_RETRIES 5
#define MAX_NETWORKS 8
#define MAX_SCAN_RESULTS 32

#define BIT_CONNECTED BIT0
#define BIT_FAILED BIT1

typedef struct {
    char ssid[33];     // 32 bytes + NUL
    char password[65]; // 64 bytes + NUL
    int8_t rssi;       // best signal seen in the scan
    bool seen;
} network_t;

static EventGroupHandle_t s_events;
static esp_netif_t *s_netif;
static volatile int s_retries;

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        if (s_retries < MAX_RETRIES) {
            s_retries++;
            ESP_LOGW(TAG, "disconnected, retrying (%d/%d)", s_retries, MAX_RETRIES);
            esp_wifi_connect();
        } else {
            xEventGroupSetBits(s_events, BIT_FAILED);
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *event = data;
        ESP_LOGI(TAG, "got IP " IPSTR, IP2STR(&event->ip_info.ip));
        xEventGroupSetBits(s_events, BIT_CONNECTED);
    }
}

// Reads one ssid/password pair. A missing password means an open network.
static bool load_network(nvs_handle_t nvs, const char *ssid_key, const char *pass_key, network_t *net)
{
    size_t len = sizeof(net->ssid);
    if (nvs_get_str(nvs, ssid_key, net->ssid, &len) != ESP_OK || net->ssid[0] == '\0') {
        return false;
    }
    len = sizeof(net->password);
    if (nvs_get_str(nvs, pass_key, net->password, &len) != ESP_OK) {
        net->password[0] = '\0';
    }
    return true;
}

// Loads the plain "ssid"/"password" pair, then "ssid0".."ssid7" with their
// matching "passwordN". Returns how many networks were found.
static int load_networks(network_t *nets)
{
    nvs_handle_t nvs;
    if (nvs_open("wifi", NVS_READONLY, &nvs) != ESP_OK) {
        return 0;
    }
    int count = 0;
    if (load_network(nvs, "ssid", "password", &nets[count])) {
        count++;
    }
    for (int i = 0; i < MAX_NETWORKS && count < MAX_NETWORKS; i++) {
        char ssid_key[16], pass_key[16];
        snprintf(ssid_key, sizeof(ssid_key), "ssid%d", i);
        snprintf(pass_key, sizeof(pass_key), "password%d", i);
        if (load_network(nvs, ssid_key, pass_key, &nets[count])) {
            count++;
        }
    }
    nvs_close(nvs);
    return count;
}

// Scans once and records which known networks are in range, and how strong.
static esp_err_t scan(network_t *nets, int count)
{
    ESP_RETURN_ON_ERROR(esp_wifi_scan_start(NULL, true), TAG, "scan");

    uint16_t found = MAX_SCAN_RESULTS;
    wifi_ap_record_t *aps = calloc(found, sizeof(*aps));
    if (!aps) {
        esp_wifi_clear_ap_list();
        return ESP_ERR_NO_MEM;
    }
    const esp_err_t err = esp_wifi_scan_get_ap_records(&found, aps);
    esp_wifi_clear_ap_list(); // frees anything past MAX_SCAN_RESULTS
    if (err != ESP_OK) {
        free(aps);
        return err;
    }

    for (int n = 0; n < count; n++) {
        for (int a = 0; a < found; a++) {
            if (strcmp((const char *)aps[a].ssid, nets[n].ssid) == 0 &&
                (!nets[n].seen || aps[a].rssi > nets[n].rssi)) {
                nets[n].seen = true;
                nets[n].rssi = aps[a].rssi;
            }
        }
    }
    free(aps);
    return ESP_OK;
}

// Joins one network, waiting for an IP address.
static bool try_network(const network_t *net)
{
    wifi_config_t config = {0};
    memcpy(config.sta.ssid, net->ssid, strnlen(net->ssid, sizeof(config.sta.ssid)));
    memcpy(config.sta.password, net->password, strnlen(net->password, sizeof(config.sta.password)));
    // If several access points share the name, join the strongest.
    config.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    config.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    if (esp_wifi_set_config(WIFI_IF_STA, &config) != ESP_OK) {
        return false;
    }

    xEventGroupClearBits(s_events, BIT_CONNECTED | BIT_FAILED);
    s_retries = 0;
    ESP_LOGI(TAG, "connecting to \"%s\" (%d dBm)", net->ssid, net->rssi);
    if (esp_wifi_connect() != ESP_OK) {
        return false;
    }
    const EventBits_t bits = xEventGroupWaitBits(s_events, BIT_CONNECTED | BIT_FAILED, pdFALSE, pdFALSE,
                                                 pdMS_TO_TICKS(CONNECT_TIMEOUT_MS));
    if (bits & BIT_CONNECTED) {
        return true;
    }
    ESP_LOGW(TAG, "could not join \"%s\"", net->ssid);
    s_retries = MAX_RETRIES; // stop the event handler reconnecting
    esp_wifi_disconnect();
    return false;
}

static esp_err_t start_driver(void)
{
    s_events = xEventGroupCreate();
    ESP_RETURN_ON_FALSE(s_events, ESP_ERR_NO_MEM, TAG, "event group");

    ESP_RETURN_ON_ERROR(esp_netif_init(), TAG, "netif init");
    const esp_err_t err = esp_event_loop_create_default();
    ESP_RETURN_ON_FALSE(err == ESP_OK || err == ESP_ERR_INVALID_STATE, err, TAG, "event loop");
    s_netif = esp_netif_create_default_wifi_sta();

    const wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_RETURN_ON_ERROR(esp_wifi_init(&init), TAG, "wifi init");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL), TAG, "handler");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL), TAG, "handler");

    // Credentials live in our own NVS namespace; don't let the driver keep a copy.
    ESP_RETURN_ON_ERROR(esp_wifi_set_storage(WIFI_STORAGE_RAM), TAG, "storage");
    ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_STA), TAG, "mode");
    ESP_RETURN_ON_ERROR(esp_wifi_start(), TAG, "start");
    return ESP_OK;
}

esp_err_t wifi_connect(void)
{
    network_t nets[MAX_NETWORKS] = {0};
    const int count = load_networks(nets);
    if (count == 0) {
        ESP_LOGW(TAG, "no credentials in NVS; run esp32/flash_wifi.sh");
        return ESP_ERR_NVS_NOT_FOUND;
    }

    esp_err_t err = start_driver();
    if (err == ESP_OK) {
        err = scan(nets, count);
    }
    if (err != ESP_OK) {
        wifi_disconnect();
        return err;
    }

    // Try the known networks in range, strongest first.
    for (;;) {
        network_t *best = NULL;
        for (int i = 0; i < count; i++) {
            if (nets[i].seen && (!best || nets[i].rssi > best->rssi)) {
                best = &nets[i];
            }
        }
        if (!best) {
            break;
        }
        if (try_network(best)) {
            return ESP_OK;
        }
        best->seen = false; // don't try it again
    }

    ESP_LOGE(TAG, "could not join any of %d known network(s)", count);
    wifi_disconnect();
    return ESP_ERR_TIMEOUT;
}

void wifi_disconnect(void)
{
    esp_event_handler_unregister(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event);
    esp_event_handler_unregister(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event);
    esp_wifi_disconnect();
    esp_wifi_stop();
    esp_wifi_deinit();
    if (s_netif) {
        esp_netif_destroy_default_wifi(s_netif);
        s_netif = NULL;
    }
    if (s_events) {
        vEventGroupDelete(s_events);
        s_events = NULL;
    }
}
