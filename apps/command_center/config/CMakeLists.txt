if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    cmake_minimum_required(VERSION 3.25)
    project(RadarConfigStandalone LANGUAGES CXX)
    enable_testing()
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.12 REQUIRED COMPONENTS Core Widgets)

if(NOT TARGET radar_config_core)
    add_subdirectory(
        "${CMAKE_CURRENT_LIST_DIR}/../../../src/config"
        "${CMAKE_CURRENT_BINARY_DIR}/src-config"
    )
endif()

if(TARGET radar_network AND TARGET radar_config_fixture)
    add_library(radar_config_udp_adapter STATIC
        "${CMAKE_CURRENT_LIST_DIR}/radar_config_command_service.h"
        "${CMAKE_CURRENT_LIST_DIR}/radar_config_command_service.cpp"
    )
    target_include_directories(radar_config_udp_adapter PUBLIC "${CMAKE_CURRENT_LIST_DIR}")
    target_link_libraries(radar_config_udp_adapter PUBLIC radar_config_core radar_network)
    add_executable(radar_config_udp_demo "${CMAKE_CURRENT_LIST_DIR}/udp_main.cpp")
    target_link_libraries(radar_config_udp_demo PRIVATE radar_config_ui radar_config_udp_adapter)
    if(MSVC)
        target_compile_options(radar_config_udp_adapter PRIVATE /utf-8)
        target_compile_options(radar_config_udp_demo PRIVATE /utf-8)
    endif()
endif()

if(BUILD_TESTING AND TARGET radar_config_udp_demo)
    foreach(scenario ack0 ack0-success ack-fail ack0-only no-ack retry-success)
        add_test(NAME config_udp_${scenario} COMMAND radar_config_udp_demo
            --check ${scenario} --fixture $<TARGET_FILE:radar_config_fixture>)
        set_tests_properties(config_udp_${scenario} PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 12)
    endforeach()
    add_test(NAME config_udp_local_port COMMAND radar_config_udp_demo
        --check ack0-success
        --fixture $<TARGET_FILE:radar_config_fixture>
        --local-port 0
        --verify-ports)
    set_tests_properties(config_udp_local_port PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 12)
endif()
