cmake_minimum_required(VERSION 3.25)
project(RadarConfigStandalone LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.12 REQUIRED COMPONENTS Core Widgets)
include(CTest)

set(CONFIG_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../src/config")
set(TEST_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../tests/unit/config")

add_library(radar_config_core STATIC
    "${CONFIG_ROOT}/config_command.h"
    "${CONFIG_ROOT}/config_command_service.h"
    "${CONFIG_ROOT}/config_controller.h"
    "${CONFIG_ROOT}/config_controller.cpp"
)
set_target_properties(radar_config_core PROPERTIES AUTOMOC ON)
target_include_directories(radar_config_core PUBLIC "${CONFIG_ROOT}")
target_link_libraries(radar_config_core PUBLIC Qt6::Core)

if(BUILD_TESTING)
    add_executable(config_controller_test "${TEST_ROOT}/config_controller_test.cpp")
    target_include_directories(config_controller_test PRIVATE "${TEST_ROOT}")
    target_link_libraries(config_controller_test PRIVATE radar_config_core)
    add_test(NAME config_controller COMMAND config_controller_test)
endif()
