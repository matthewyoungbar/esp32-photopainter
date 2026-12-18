idf_component_register(SRCS "photopainter.c" "epd.c" "pmic.c" "wifi.c" "ota.c"
                         "board_i2c.c" "shtc3.c" "canvas.c" "font.c" "overlay.c"
                         "clock.c" "hibernate.c"
                    INCLUDE_DIRS "."
                    PRIV_REQUIRES esp_driver_gpio esp_driver_i2c esp_driver_spi esp_timer
                                  esp_wifi esp_netif esp_event nvs_flash
                                  esp_https_ota esp_http_client app_update mbedtls
                    EMBED_FILES "image.bin")
