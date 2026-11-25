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

add_library(radar_config_ui STATIC
    "${CMAKE_CURRENT_LIST_DIR}/config_panel.h"
    "${CMAKE_CURRENT_LIST_DIR}/config_panel.cpp"
)
set_target_properties(radar_config_ui PROPERTIES AUTOMOC ON)
target_include_directories(radar_config_ui PUBLIC "${CMAKE_CURRENT_LIST_DIR}")
target_link_libraries(radar_config_ui PUBLIC radar_config_core Qt6::Widgets)

add_library(radar_config_demo_service STATIC
    "${CMAKE_CURRENT_LIST_DIR}/demo_command_service.h"
    "${CMAKE_CURRENT_LIST_DIR}/demo_command_service.cpp"
)
set_target_properties(radar_config_demo_service PROPERTIES AUTOMOC ON)
target_include_directories(radar_config_demo_service PUBLIC "${CMAKE_CURRENT_LIST_DIR}")
target_link_libraries(radar_config_demo_service PUBLIC radar_config_core)

add_executable(radar_config_demo "${CMAKE_CURRENT_LIST_DIR}/main.cpp")
target_link_libraries(radar_config_demo PRIVATE radar_config_ui radar_config_demo_service)

if(TARGET radar_network AND TARGET radar_config_fixture)
    add_executable(radar_config_udp_demo udp_main.cpp radar_config_command_service.cpp)
    target_link_libraries(radar_config_udp_demo PRIVATE radar_config_ui radar_network)
    if(MSVC)
        target_compile_options(radar_config_udp_demo PRIVATE /utf-8)
    endif()
endif()

if(BUILD_TESTING)
    add_executable(config_controller_test "${TEST_ROOT}/config_controller_test.cpp")
    target_include_directories(config_controller_test PRIVATE "${TEST_ROOT}")
    target_link_libraries(config_controller_test PRIVATE radar_config_core)
    add_test(NAME config_controller COMMAND config_controller_test)

    add_executable(config_panel_test "${TEST_ROOT}/config_panel_test.cpp")
    target_include_directories(config_panel_test PRIVATE "${TEST_ROOT}")
    target_link_libraries(config_panel_test PRIVATE radar_config_ui)
    add_test(NAME config_panel COMMAND config_panel_test)
    add_test(NAME config_demo_smoke COMMAND radar_config_demo --check)
    set_tests_properties(config_panel config_demo_smoke
        PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    if(TARGET radar_config_udp_demo)
        foreach(scenario ack0 ack0-success ack-fail ack0-only no-ack retry-success)
            add_test(NAME config_udp_${scenario} COMMAND radar_config_udp_demo
                --check ${scenario} --fixture $<TARGET_FILE:radar_config_fixture>)
            set_tests_properties(config_udp_${scenario} PROPERTIES
                ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 12)
        endforeach()
    endif()
endif()
