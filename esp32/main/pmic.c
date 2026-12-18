#include "pmic.h"

#include "board_i2c.h"
#include "esp_check.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define AXP2101_ADDR 0x34
#define REG_LDO_ONOFF 0x90 // bit 3: ALDO4 enable
#define REG_ALDO4_VOLTAGE 0x95 // bits 0-4: 500 mV + n * 100 mV

#define ALDO4_ENABLE (1 << 3)
#define ALDO4_VOLTAGE_MASK 0x1F
#define ALDO4_3V3 ((3300 - 500) / 100)

#define I2C_TIMEOUT_MS 100

static const char *TAG = "pmic";

static i2c_master_dev_handle_t s_dev;

// Replaces the bits in mask, preserving the rest: the same registers control
// rails that power other parts of the board.
static esp_err_t update_reg(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t mask, uint8_t value)
{
    uint8_t old;
    ESP_RETURN_ON_ERROR(i2c_master_transmit_receive(dev, &reg, 1, &old, 1, I2C_TIMEOUT_MS),
                        TAG, "read reg 0x%02x", reg);
    const uint8_t buf[] = {reg, (old & ~mask) | value};
    ESP_RETURN_ON_ERROR(i2c_master_transmit(dev, buf, sizeof(buf), I2C_TIMEOUT_MS),
                        TAG, "write reg 0x%02x", reg);
    return ESP_OK;
}

static esp_err_t device(i2c_master_dev_handle_t *dev)
{
    if (!s_dev) {
        ESP_RETURN_ON_ERROR(board_i2c_add_device(AXP2101_ADDR, &s_dev), TAG, "add AXP2101");
    }
    *dev = s_dev;
    return ESP_OK;
}

esp_err_t pmic_enable_epd_power(void)
{
    i2c_master_dev_handle_t dev;
    ESP_RETURN_ON_ERROR(device(&dev), TAG, "device");

    ESP_RETURN_ON_ERROR(update_reg(dev, REG_ALDO4_VOLTAGE, ALDO4_VOLTAGE_MASK, ALDO4_3V3),
                        TAG, "set ALDO4 voltage");
    ESP_RETURN_ON_ERROR(update_reg(dev, REG_LDO_ONOFF, ALDO4_ENABLE, ALDO4_ENABLE),
                        TAG, "enable ALDO4");

    vTaskDelay(pdMS_TO_TICKS(50)); // let the rail settle
    return ESP_OK;
}

esp_err_t pmic_disable_epd_power(void)
{
    i2c_master_dev_handle_t dev;
    ESP_RETURN_ON_ERROR(device(&dev), TAG, "device");
    return update_reg(dev, REG_LDO_ONOFF, ALDO4_ENABLE, 0);
}
