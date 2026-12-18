// Commands and conversions follow the Sensirion SHTC3 datasheet.
#include "shtc3.h"

#include "board_i2c.h"
#include "esp_check.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "rom/ets_sys.h"

#define SHTC3_ADDR 0x70

#define CMD_WAKEUP 0x3517
#define CMD_SLEEP 0xB098
#define CMD_MEASURE_T_FIRST 0x7866 // normal mode, no clock stretching

#define WAKEUP_US 300     // datasheet maximum is 240 us
#define MEASURE_MS 13     // datasheet maximum is 12.1 ms
#define READ_ATTEMPTS 5   // the sensor refuses reads (NACK) until it's done
#define I2C_TIMEOUT_MS 100

static const char *TAG = "shtc3";

static i2c_master_dev_handle_t s_dev;

static esp_err_t command(uint16_t cmd)
{
    const uint8_t buf[] = {cmd >> 8, cmd & 0xFF};
    return i2c_master_transmit(s_dev, buf, sizeof(buf), I2C_TIMEOUT_MS);
}

// CRC-8, polynomial 0x31, initial value 0xFF.
static uint8_t crc8(const uint8_t *data, size_t len)
{
    uint8_t crc = 0xFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; bit++) {
            crc = (crc & 0x80) ? (uint8_t)(crc << 1) ^ 0x31 : (uint8_t)(crc << 1);
        }
    }
    return crc;
}

// Each 16-bit word arrives as two data bytes followed by their CRC.
static esp_err_t word(const uint8_t *raw, uint16_t *out)
{
    ESP_RETURN_ON_FALSE(crc8(raw, 2) == raw[2], ESP_ERR_INVALID_CRC, TAG, "bad CRC");
    *out = (uint16_t)(raw[0] << 8 | raw[1]);
    return ESP_OK;
}

esp_err_t shtc3_read(shtc3_reading_t *out)
{
    if (!s_dev) {
        ESP_RETURN_ON_ERROR(board_i2c_add_device(SHTC3_ADDR, &s_dev), TAG, "add device");
    }

    ESP_RETURN_ON_ERROR(command(CMD_WAKEUP), TAG, "wake up");
    ets_delay_us(WAKEUP_US);

    esp_err_t err = command(CMD_MEASURE_T_FIRST);
    uint8_t raw[6];
    if (err == ESP_OK) {
        // vTaskDelay(n) can return up to a tick early, and a tick is 10 ms at
        // the default 100 Hz, so wait one tick longer than the measurement.
        vTaskDelay(pdMS_TO_TICKS(MEASURE_MS) + 1);
        for (int attempt = 1; attempt <= READ_ATTEMPTS; attempt++) {
            err = i2c_master_receive(s_dev, raw, sizeof(raw), I2C_TIMEOUT_MS);
            if (err == ESP_OK) {
                break;
            }
            vTaskDelay(1);
        }
    }
    command(CMD_SLEEP); // even after a failure, to save power
    ESP_RETURN_ON_ERROR(err, TAG, "measure");

    uint16_t t, rh;
    ESP_RETURN_ON_ERROR(word(&raw[0], &t), TAG, "temperature");
    ESP_RETURN_ON_ERROR(word(&raw[3], &rh), TAG, "humidity");
    out->temperature_c = -45.0f + 175.0f * t / 65536.0f;
    out->humidity_pct = 100.0f * rh / 65536.0f;
    return ESP_OK;
}
