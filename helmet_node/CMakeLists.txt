# The following five lines of boilerplate have to be in your project's
# CMakeLists in this exact order for cmake to work correctly
cmake_minimum_required(VERSION 3.16)

set(IDF_TARGET "esp32s3")
set(EXTRA_COMPONENT_DIRS "hardware_tests")
option(HELMET_EXPERIMENTAL_TILT_CONFIRM_ONLY
       "Treat IMU impacts as diagnostics and require confirmed tilt" OFF)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(smart_helmet_iot)

foreach(component main system_state accident_detector hardware_tests)
    idf_component_get_property(lib ${component} COMPONENT_LIB)
    target_compile_definitions(${lib} PRIVATE
        HELMET_EXPERIMENTAL_TILT_CONFIRM_ONLY=$<BOOL:${HELMET_EXPERIMENTAL_TILT_CONFIRM_ONLY}>)
endforeach()
