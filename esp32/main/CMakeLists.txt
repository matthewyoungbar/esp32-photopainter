idf_component_register(SRCS "photopainter.c" "epd.c" "pmic.c"
                    INCLUDE_DIRS "."
                    PRIV_REQUIRES esp_driver_gpio esp_driver_i2c esp_driver_spi esp_timer
                    EMBED_FILES "image.bin")
