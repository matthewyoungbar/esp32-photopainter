// Register values and sequencing follow Waveshare's PhotoPainter firmware:
// https://github.com/waveshareteam/ESP32-S3-PhotoPainter
#include "epd.h"

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define PIN_DC GPIO_NUM_8
#define PIN_CS GPIO_NUM_9
#define PIN_SCLK GPIO_NUM_10
#define PIN_MOSI GPIO_NUM_11
#define PIN_RST GPIO_NUM_12
#define PIN_BUSY GPIO_NUM_13 // low while the panel is busy

#define SPI_CLOCK_HZ (10 * 1000 * 1000)
#define CHUNK_SIZE 4000

#define CMD_POWER_OFF 0x02
#define CMD_POWER_ON 0x04
#define CMD_DEEP_SLEEP 0x07
#define CMD_DATA_START 0x10
#define CMD_REFRESH 0x12

#define READY_TIMEOUT_MS 5000
#define REFRESH_TIMEOUT_MS 60000

static const char *TAG = "epd";

static spi_device_handle_t s_spi;

static esp_err_t spi_write(const uint8_t *data, size_t len)
{
    spi_transaction_t t = {.length = len * 8, .tx_buffer = data};
    return spi_device_polling_transmit(s_spi, &t);
}

static esp_err_t send(uint8_t cmd, const uint8_t *data, size_t len)
{
    gpio_set_level(PIN_DC, 0);
    gpio_set_level(PIN_CS, 0);
    esp_err_t err = spi_write(&cmd, 1);
    gpio_set_level(PIN_CS, 1);

    if (err == ESP_OK && len > 0) {
        gpio_set_level(PIN_DC, 1);
        gpio_set_level(PIN_CS, 0);
        err = spi_write(data, len);
        gpio_set_level(PIN_CS, 1);
    }
    return err;
}

static esp_err_t wait_ready(uint32_t timeout_ms)
{
    const int64_t deadline = esp_timer_get_time() + timeout_ms * 1000LL;
    do {
        // Sleeping first gives BUSY time to assert after a command.
        vTaskDelay(pdMS_TO_TICKS(20));
        if (gpio_get_level(PIN_BUSY)) {
            return ESP_OK;
        }
    } while (esp_timer_get_time() < deadline);

    ESP_LOGE(TAG, "panel still busy after %lu ms", (unsigned long)timeout_ms);
    return ESP_ERR_TIMEOUT;
}

static void reset(void)
{
    gpio_set_level(PIN_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(50));
    gpio_set_level(PIN_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(20));
    gpio_set_level(PIN_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(50));
}

esp_err_t epd_init(void)
{
    // Idle levels, set before the pins become outputs.
    gpio_set_level(PIN_CS, 1);
    gpio_set_level(PIN_RST, 1);
    const gpio_config_t out_cfg = {
        .pin_bit_mask = (1ULL << PIN_DC) | (1ULL << PIN_CS) | (1ULL << PIN_RST),
        .mode = GPIO_MODE_OUTPUT,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&out_cfg), TAG, "configure outputs");
    const gpio_config_t busy_cfg = {
        .pin_bit_mask = 1ULL << PIN_BUSY,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&busy_cfg), TAG, "configure BUSY");

    const spi_bus_config_t bus_cfg = {
        .mosi_io_num = PIN_MOSI,
        .miso_io_num = -1,
        .sclk_io_num = PIN_SCLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = CHUNK_SIZE,
    };
    ESP_RETURN_ON_ERROR(spi_bus_initialize(SPI2_HOST, &bus_cfg, SPI_DMA_CH_AUTO), TAG, "init SPI bus");
    const spi_device_interface_config_t dev_cfg = {
        .clock_speed_hz = SPI_CLOCK_HZ,
        .mode = 0,
        .spics_io_num = -1, // driven by hand: CS stays low across frame chunks
        .queue_size = 1,
    };
    ESP_RETURN_ON_ERROR(spi_bus_add_device(SPI2_HOST, &dev_cfg, &s_spi), TAG, "add SPI device");

    reset();
    ESP_RETURN_ON_ERROR(wait_ready(READY_TIMEOUT_MS), TAG, "reset");

    static const struct {
        uint8_t cmd;
        uint8_t len;
        uint8_t data[6];
    } init_seq[] = {
        {0xAA, 6, {0x49, 0x55, 0x20, 0x08, 0x09, 0x18}}, // unlock command set
        {0x01, 1, {0x3F}},                               // power setting
        {0x00, 2, {0x5F, 0x69}},                         // panel setting
        {0x03, 4, {0x00, 0x54, 0x00, 0x44}},             // power-off sequence
        {0x05, 4, {0x40, 0x1F, 0x1F, 0x2C}},             // booster soft start 1
        {0x06, 4, {0x6F, 0x1F, 0x17, 0x49}},             // booster soft start 2
        {0x08, 4, {0x6F, 0x1F, 0x1F, 0x22}},             // booster soft start 3
        {0x30, 1, {0x03}},                               // PLL
        {0x50, 1, {0x3F}},                               // VCOM and data interval
        {0x60, 2, {0x02, 0x00}},                         // TCON
        {0x61, 4, {0x03, 0x20, 0x01, 0xE0}},             // resolution: 800x480
        {0x84, 1, {0x01}},
        {0xE3, 1, {0x2F}},                               // power saving
    };
    for (size_t i = 0; i < sizeof(init_seq) / sizeof(init_seq[0]); i++) {
        ESP_RETURN_ON_ERROR(send(init_seq[i].cmd, init_seq[i].data, init_seq[i].len),
                            TAG, "init command 0x%02x", init_seq[i].cmd);
    }
    return ESP_OK;
}

// Sends the frame rotated 180 degrees, because the panel is mounted upside down
// in the PhotoPainter. Reversing the pixel order is the whole rotation.
static esp_err_t send_frame(const uint8_t *frame)
{
    static DMA_ATTR uint8_t chunk[CHUNK_SIZE];
    _Static_assert(EPD_FRAME_SIZE % CHUNK_SIZE == 0, "frame must be a whole number of chunks");

    ESP_RETURN_ON_ERROR(send(CMD_DATA_START, NULL, 0), TAG, "start frame");

    esp_err_t err = ESP_OK;
    const uint8_t *src = frame + EPD_FRAME_SIZE;
    gpio_set_level(PIN_DC, 1);
    gpio_set_level(PIN_CS, 0);
    while (src > frame && err == ESP_OK) {
        for (size_t i = 0; i < CHUNK_SIZE; i++) {
            const uint8_t b = *--src;
            chunk[i] = (uint8_t)(b << 4 | b >> 4);
        }
        err = spi_write(chunk, CHUNK_SIZE);
    }
    gpio_set_level(PIN_CS, 1);
    return err;
}

esp_err_t epd_display(const uint8_t *frame, size_t len)
{
    ESP_RETURN_ON_FALSE(len == EPD_FRAME_SIZE, ESP_ERR_INVALID_SIZE, TAG,
                        "frame is %u bytes, want %u", (unsigned)len, (unsigned)EPD_FRAME_SIZE);

    ESP_RETURN_ON_ERROR(send(CMD_POWER_ON, NULL, 0), TAG, "power on");
    ESP_RETURN_ON_ERROR(wait_ready(READY_TIMEOUT_MS), TAG, "power on");
    ESP_RETURN_ON_ERROR(send_frame(frame), TAG, "send frame");

    ESP_LOGI(TAG, "refreshing");
    const int64_t start = esp_timer_get_time();
    const uint8_t zero = 0x00;
    esp_err_t err = send(CMD_REFRESH, &zero, 1);
    if (err == ESP_OK) {
        err = wait_ready(REFRESH_TIMEOUT_MS);
    }
    const int elapsed_ms = (int)((esp_timer_get_time() - start) / 1000);

    // Always try to drop the panel's high-voltage rails, even after a failure.
    esp_err_t off_err = send(CMD_POWER_OFF, &zero, 1);
    if (off_err == ESP_OK) {
        off_err = wait_ready(READY_TIMEOUT_MS);
    }
    ESP_RETURN_ON_ERROR(err, TAG, "refresh");
    ESP_RETURN_ON_ERROR(off_err, TAG, "power off");

    // BUSY is pulled up, so a dead or disconnected panel looks instantly ready.
    ESP_RETURN_ON_FALSE(elapsed_ms > 1000, ESP_ERR_INVALID_RESPONSE, TAG,
                        "refresh ended after %d ms; panel not responding", elapsed_ms);
    ESP_LOGI(TAG, "refresh took %d ms", elapsed_ms);
    return ESP_OK;
}

esp_err_t epd_sleep(void)
{
    const uint8_t check = 0xA5;
    return send(CMD_DEEP_SLEEP, &check, 1);
}
