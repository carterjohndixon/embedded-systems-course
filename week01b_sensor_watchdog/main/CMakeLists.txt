# The "main" component.
#   SRCS:     every .cpp/.c file to compile. Add new files here.
#   REQUIRES: IDF components you use, e.g. esp_driver_i2c, esp_driver_gpio,
#             esp_wifi, nvs_flash, esp_http_server.
idf_component_register(SRCS "main.cpp"
                       INCLUDE_DIRS "."
                       REQUIRES esp_driver_gpio spi_flash bme280 esp_driver_i2c)
