#include "pmic.h"

#include "driver/i2c_master.h"
#include "esp_check.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define PIN_SDA GPIO_NUM_47
#define PIN_SCL GPIO_NUM_48

#define AXP2101_ADDR 0x34
#define REG_LDO_ONOFF 0x90 // bit 3: ALDO4 enable
#define REG_ALDO4_VOLTAGE 0x95 // bits 0-4: 500 mV + n * 100 mV

#define ALDO4_ENABLE (1 << 3)
#define ALDO4_VOLTAGE_MASK 0x1F
#define ALDO4_3V3 ((3300 - 500) / 100)

#define I2C_TIMEOUT_MS 100

static const char *TAG = "pmic";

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

esp_err_t pmic_enable_epd_power(void)
{
    const i2c_master_bus_config_t bus_cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = PIN_SDA,
        .scl_io_num = PIN_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    i2c_master_bus_handle_t bus;
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus_cfg, &bus), TAG, "create I2C bus");

    const i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = AXP2101_ADDR,
        .scl_speed_hz = 100000,
    };
    i2c_master_dev_handle_t dev;
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bus, &dev_cfg, &dev), TAG, "add AXP2101");

    ESP_RETURN_ON_ERROR(update_reg(dev, REG_ALDO4_VOLTAGE, ALDO4_VOLTAGE_MASK, ALDO4_3V3),
                        TAG, "set ALDO4 voltage");
    ESP_RETURN_ON_ERROR(update_reg(dev, REG_LDO_ONOFF, ALDO4_ENABLE, ALDO4_ENABLE),
                        TAG, "enable ALDO4");

    vTaskDelay(pdMS_TO_TICKS(50)); // let the rail settle
    return ESP_OK;
}
