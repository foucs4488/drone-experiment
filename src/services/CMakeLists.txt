cmake_minimum_required(VERSION 3.25)
project(C08SimulationAdapter LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.12 REQUIRED COMPONENTS Core Network)

# 独立构建时补上 B 的协议目标；被根工程 add_subdirectory 时直接复用。
if(NOT TARGET radar_protocol)
    add_library(radar_protocol STATIC ${CMAKE_CURRENT_SOURCE_DIR}/../protocol/radar_protocol.cpp)
    target_include_directories(radar_protocol PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../protocol)
    target_link_libraries(radar_protocol PUBLIC Qt6::Core)
    if(MSVC)
        target_compile_options(radar_protocol PRIVATE /utf-8)
    endif()
endif()

add_library(radar_simulation_adapter STATIC simulation_adapter.cpp)
target_include_directories(radar_simulation_adapter PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)

# 独立构建时补上坐标模块；被根工程 add_subdirectory 时直接复用。
if(NOT TARGET radar_coordinates)
    add_library(radar_coordinates STATIC ${CMAKE_CURRENT_SOURCE_DIR}/../simulation/coordinates.cpp)
    target_include_directories(radar_coordinates PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
    if(MSVC)
        target_compile_options(radar_coordinates PRIVATE /utf-8)
    endif()
endif()

target_link_libraries(radar_simulation_adapter PUBLIC radar_protocol radar_coordinates)

# 独立构建时补上 B 的网络目标；被根工程 add_subdirectory 时直接复用。
if(NOT TARGET radar_network)
    add_library(radar_network STATIC
        ${CMAKE_CURRENT_SOURCE_DIR}/../network/udp_transport.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/../network/command_manager.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/../network/radar_service.cpp)
    set_target_properties(radar_network PROPERTIES AUTOMOC ON)
    target_include_directories(radar_network PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../network)
    target_link_libraries(radar_network PUBLIC radar_protocol Qt6::Network)
    if(MSVC)
        target_compile_options(radar_network PRIVATE /utf-8)
    endif()
endif()

add_library(radar_simulation_publisher STATIC simulation_publisher.cpp)
target_link_libraries(radar_simulation_publisher PUBLIC radar_simulation_adapter radar_network)
if(MSVC)
    target_compile_options(radar_simulation_publisher PRIVATE /utf-8 /W4)
endif()

# 独立构建时补上 C-03/C-05 的仿真核心；根工程会复用已有目标。
if(NOT TARGET radar_simulation_core)
    add_library(radar_simulation_core STATIC
        ${CMAKE_CURRENT_SOURCE_DIR}/../simulation/target_motion.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/../simulation/target_lifecycle.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/../simulation/radar_state_machine.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/../simulation/scenario.cpp)
    target_include_directories(radar_simulation_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
    target_link_libraries(radar_simulation_core PUBLIC radar_coordinates)
    if(MSVC)
        target_compile_options(radar_simulation_core PRIVATE /utf-8 /W4)
    endif()
endif()

add_library(radar_simulation_command_responder STATIC simulation_command_responder.cpp)
target_link_libraries(radar_simulation_command_responder PUBLIC
    radar_simulation_core radar_network)
if(MSVC)
    target_compile_options(radar_simulation_command_responder PRIVATE /utf-8 /W4)
endif()

# E02 联调用的仿真雷达命令端；由根工程 add_subdirectory(src/services) 构建。
add_executable(simulation_radar_fixture
    ${CMAKE_CURRENT_SOURCE_DIR}/../../tools/simulation_radar_fixture/main.cpp)
target_link_libraries(simulation_radar_fixture PRIVATE radar_simulation_command_responder)
if(MSVC)
    target_compile_options(simulation_radar_fixture PRIVATE /utf-8 /W4)
endif()

# 持续发送航迹/状态的仿真数据流；供 D 的显示端联调。
add_executable(simulation_stream
    ${CMAKE_CURRENT_SOURCE_DIR}/../../tools/simulation_stream/main.cpp)
target_link_libraries(simulation_stream PRIVATE
    radar_simulation_adapter radar_simulation_core radar_protocol Qt6::Network)
if(MSVC)
    target_compile_options(simulation_stream PRIVATE /utf-8 /W4)
endif()
if(MSVC)
    target_compile_options(radar_simulation_adapter PRIVATE /utf-8 /W4)
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(simulation_adapter_test
        ${CMAKE_CURRENT_SOURCE_DIR}/../../tests/unit/services/simulation_adapter_test.cpp)
    target_link_libraries(simulation_adapter_test PRIVATE radar_simulation_adapter)
    if(MSVC)
        target_compile_options(simulation_adapter_test PRIVATE /utf-8 /W4)
    endif()
    add_test(NAME simulation_adapter COMMAND simulation_adapter_test)

    add_executable(simulation_loopback_test
        ${CMAKE_CURRENT_SOURCE_DIR}/../../tests/integration/services/simulation_loopback_test.cpp)
    target_link_libraries(simulation_loopback_test PRIVATE radar_simulation_publisher)
    if(MSVC)
        target_compile_options(simulation_loopback_test PRIVATE /utf-8 /W4)
    endif()
    add_test(NAME simulation_loopback COMMAND simulation_loopback_test)
    set_tests_properties(simulation_loopback PROPERTIES TIMEOUT 10)

    add_executable(simulation_command_responder_test
        ${CMAKE_CURRENT_SOURCE_DIR}/../../tests/unit/services/simulation_command_responder_test.cpp)
    target_link_libraries(simulation_command_responder_test PRIVATE
        radar_simulation_command_responder)
    if(MSVC)
        target_compile_options(simulation_command_responder_test PRIVATE /utf-8 /W4)
    endif()
    add_test(NAME simulation_command_responder COMMAND simulation_command_responder_test)
endif()
