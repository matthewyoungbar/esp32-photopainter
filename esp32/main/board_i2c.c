#include "board_i2c.h"

#include "esp_check.h"

#define PIN_SDA GPIO_NUM_47
#define PIN_SCL GPIO_NUM_48
#define BUS_SPEED_HZ 100000

static const char *TAG = "board_i2c";

static i2c_master_bus_handle_t s_bus;

esp_err_t board_i2c_bus(i2c_master_bus_handle_t *bus)
{
    if (!s_bus) {
        const i2c_master_bus_config_t cfg = {
            .i2c_port = I2C_NUM_0,
            .sda_io_num = PIN_SDA,
            .scl_io_num = PIN_SCL,
            .clk_source = I2C_CLK_SRC_DEFAULT,
            .glitch_ignore_cnt = 7,
            .flags.enable_internal_pullup = true,
        };
        ESP_RETURN_ON_ERROR(i2c_new_master_bus(&cfg, &s_bus), TAG, "create bus");
    }
    *bus = s_bus;
    return ESP_OK;
}

esp_err_t board_i2c_add_device(uint16_t address, i2c_master_dev_handle_t *dev)
{
    i2c_master_bus_handle_t bus;
    ESP_RETURN_ON_ERROR(board_i2c_bus(&bus), TAG, "bus");
    const i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = address,
        .scl_speed_hz = BUS_SPEED_HZ,
    };
    return i2c_master_bus_add_device(bus, &cfg, dev);
}
