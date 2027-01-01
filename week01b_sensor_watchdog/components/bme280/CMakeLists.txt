# bme280 component: a reusable BME280 driver.
#   SRCS:         the component's source files
#   INCLUDE_DIRS: public headers; anything that REQUIRES bme280 can include them
#   REQUIRES:     components our *public header* uses. bme280.h includes
#                 driver/i2c_master.h, so users of this component need it too.
idf_component_register(SRCS "src/bme280.cpp"
                       INCLUDE_DIRS "include"
                       REQUIRES esp_driver_i2c)
