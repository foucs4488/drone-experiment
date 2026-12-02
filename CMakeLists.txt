cmake_minimum_required(VERSION 3.25)
project(DroneExperiment LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.12 REQUIRED COMPONENTS Core Network)
include(CTest)
add_subdirectory(tools/qt_env_check)

add_library(radar_protocol src/protocol/radar_protocol.cpp)
target_include_directories(radar_protocol PUBLIC src/protocol)
target_link_libraries(radar_protocol PUBLIC Qt6::Core)

add_library(radar_network
    src/network/udp_transport.cpp
    src/network/command_manager.cpp
    src/network/radar_service.cpp
    src/network/radar_command_client.cpp
)
set_target_properties(radar_network PROPERTIES AUTOMOC ON)
target_include_directories(radar_network PUBLIC src/network)
target_link_libraries(radar_network PUBLIC radar_protocol Qt6::Network)

add_executable(radar_loopback_demo tools/radar_loopback_demo/main.cpp)
target_link_libraries(radar_loopback_demo PRIVATE radar_network)

add_executable(radar_config_fixture tools/radar_config_fixture/main.cpp)
target_link_libraries(radar_config_fixture PRIVATE radar_protocol Qt6::Network)

if(BUILD_TESTING)
    add_executable(protocol_test tests/unit/protocol/protocol_test.cpp)
    target_link_libraries(protocol_test PRIVATE radar_protocol)
    add_test(NAME protocol_unit COMMAND protocol_test)
    add_executable(network_test tests/integration/network/network_test.cpp)
    target_link_libraries(network_test PRIVATE radar_network)
    add_test(NAME network_integration COMMAND network_test)
    add_executable(service_test tests/integration/network/service_test.cpp)
    target_link_libraries(service_test PRIVATE radar_network)
    add_test(NAME service_integration COMMAND service_test)
    add_executable(service_signal_test tests/integration/network/service_signal_test.cpp)
    target_link_libraries(service_signal_test PRIVATE radar_network)
    add_test(NAME service_signal_lifecycle COMMAND service_signal_test)
    add_executable(config_command_test tests/integration/network/config_command_test.cpp)
    target_link_libraries(config_command_test PRIVATE radar_network)
    add_dependencies(config_command_test radar_config_fixture)
    add_test(NAME config_command_integration COMMAND config_command_test $<TARGET_FILE:radar_config_fixture>)
    set_tests_properties(config_command_integration PROPERTIES TIMEOUT 20)
    add_test(NAME loopback_demo_50hz COMMAND radar_loopback_demo)
    add_test(NAME loopback_demo_10hz COMMAND radar_loopback_demo --status-hz 10)
    set_tests_properties(protocol_unit network_integration service_integration service_signal_lifecycle
        loopback_demo_50hz loopback_demo_10hz PROPERTIES TIMEOUT 8)
endif()

# Week 1 integration: compile all independently delivered modules.
# The business-layer model mapping is still an explicit follow-up.
add_library(radar_models INTERFACE)
target_include_directories(radar_models INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/src")

add_library(radar_coordinates STATIC src/simulation/coordinates.cpp)
target_link_libraries(radar_coordinates PUBLIC radar_models)
if(MSVC)
    target_compile_options(radar_coordinates PRIVATE /utf-8)
endif()

if(BUILD_TESTING)
    add_executable(coordinates_test tests/unit/simulation/coordinates_test.cpp)
    target_link_libraries(coordinates_test PRIVATE radar_coordinates)
    if(MSVC)
        target_compile_options(coordinates_test PRIVATE /utf-8)
    endif()
    add_test(NAME coordinates_unit COMMAND coordinates_test)
endif()

# D adapter requires radar_network to have been declared above.
add_subdirectory(src/ui)

add_library(radar_simulation_core STATIC
    src/simulation/scenario.cpp
    src/simulation/target_motion.cpp
    src/simulation/target_lifecycle.cpp
    src/simulation/radar_state_machine.cpp)
target_link_libraries(radar_simulation_core PUBLIC radar_coordinates)
if(MSVC)
    target_compile_options(radar_simulation_core PRIVATE /utf-8)
endif()

if(BUILD_TESTING)
    foreach(component target_motion scenario target_lifecycle radar_state_machine)
        add_executable(${component}_test tests/unit/simulation/${component}_test.cpp)
        target_link_libraries(${component}_test PRIVATE radar_simulation_core)
        if(MSVC)
            target_compile_options(${component}_test PRIVATE /utf-8)
        endif()
        add_test(NAME ${component}_unit COMMAND ${component}_test)
    endforeach()
endif()

# C simulation publishing reuses the root protocol, network, and coordinate targets.
add_subdirectory(src/services)

# E configuration module uses a short build path to stay within MSVC limits.
add_subdirectory(src/config)

# UDP integration also depends on B's network and fixture targets.
if(TARGET radar_network AND TARGET radar_config_fixture AND
   EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/apps/command_center/config/CMakeLists.txt")
    add_subdirectory(apps/command_center/config)
endif()

add_executable(RadarSimulator apps/radar_simulator/main.cpp)
target_link_libraries(RadarSimulator PRIVATE radar_simulation_core radar_simulation_publisher
    radar_simulation_command_responder)

add_library(command_center_window STATIC apps/command_center/command_center_window.cpp)
target_include_directories(command_center_window PUBLIC apps/command_center)
target_link_libraries(command_center_window PUBLIC radar_models radar_ui_adapter
    radar_config_ui radar_config_udp_adapter)
add_executable(CommandCenter apps/command_center/main.cpp)
target_link_libraries(CommandCenter PRIVATE command_center_window)
if(MSVC)
    target_compile_options(command_center_window PRIVATE /utf-8)
endif()

if(BUILD_TESTING)
    add_executable(local_system_test tests/integration/services/local_system_test.cpp)
    target_link_libraries(local_system_test PRIVATE command_center_window)
    if(MSVC)
        target_compile_options(local_system_test PRIVATE /utf-8)
    endif()
    add_dependencies(local_system_test RadarSimulator)
    add_test(NAME local_system COMMAND local_system_test $<TARGET_FILE:RadarSimulator>)
    set_tests_properties(local_system PROPERTIES TIMEOUT 55 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

# A remains a separate offline classroom-fixture experiment.
add_subdirectory(tools/threat_assessment_check)
