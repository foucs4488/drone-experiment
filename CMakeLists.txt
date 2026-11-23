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

add_library(radar_network src/network/udp_transport.cpp src/network/command_manager.cpp src/network/radar_service.cpp)
target_include_directories(radar_network PUBLIC src/network)
target_link_libraries(radar_network PUBLIC radar_protocol Qt6::Network)

add_executable(radar_loopback_demo tools/radar_loopback_demo/main.cpp)
target_link_libraries(radar_loopback_demo PRIVATE radar_network)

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
    add_test(NAME loopback_demo_50hz COMMAND radar_loopback_demo)
    add_test(NAME loopback_demo_10hz COMMAND radar_loopback_demo --status-hz 10)
    set_tests_properties(protocol_unit network_integration service_integration
        loopback_demo_50hz loopback_demo_10hz PROPERTIES TIMEOUT 8)
endif()
