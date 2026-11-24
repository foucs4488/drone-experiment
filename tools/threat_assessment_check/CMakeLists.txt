cmake_minimum_required(VERSION 3.25)
project(A2MonitoringDemo LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4 /permissive- /utf-8)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

add_library(a2_monitoring_demo STATIC ../../src/decision/monitoring_demo.cpp)
target_include_directories(a2_monitoring_demo PRIVATE ../../src/decision)

add_executable(a2_experiments main.cpp)
target_include_directories(a2_experiments PRIVATE ../../src/decision)
target_link_libraries(a2_experiments PRIVATE a2_monitoring_demo)

include(CTest)
if(BUILD_TESTING)
    add_executable(a2_tests ../../tests/unit/decision/test_monitoring_demo.cpp)
    target_include_directories(a2_tests PRIVATE ../../src/decision)
    target_link_libraries(a2_tests PRIVATE a2_monitoring_demo)
    foreach(test_case IN ITEMS scoring sorting distances speeds invalid_values references
                              config reliability time duplicate empty large closing_disabled
                              partial_features mixed_batch reliability_batch
                              negative_evaluation_time invalid_batch)
        add_test(NAME a2.${test_case} COMMAND a2_tests ${test_case})
    endforeach()
endif()
