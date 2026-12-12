idf_component_register(
    SRCS "rfid_reader.c"
    INCLUDE_DIRS "include"
    REQUIRES log rc522 esp_driver_spi esp_driver_gpio
)
# The SPI adapter uses the driver's transport hooks from the pinned rc522 revision.
idf_component_get_property(rc522_dir rc522 COMPONENT_DIR)
target_include_directories(${COMPONENT_LIB} PRIVATE "${rc522_dir}/internal")
