idf_component_register(
    SRCS "main.c" "app_test.c" "breath_check.c"
    INCLUDE_DIRS "."
    REQUIRES mpu6050_driver gps_driver mq3_driver accident_detector event_manager system_state wifi_manager cloud_client ble_comm hardware_tests helmet_io esp_timer power_manager
)

if(HELMET_INTEGRATED_APP)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE HARDWARE_TEST_MODE=0)
endif()
