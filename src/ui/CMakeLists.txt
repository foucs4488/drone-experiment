# D 的显示模块（S1 适配层 + S2 PPI 底图 + S3 目标符号层）。
# 可独立配置（cmake -S src/ui -B build/ui），也可由 B 在根 CMake 里用
# add_subdirectory(src/ui) 引入；本文件不改动 B 的 src/protocol、src/network 与根 CMakeLists.txt。

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    cmake_minimum_required(VERSION 3.25)
    project(RadarUiStandalone LANGUAGES CXX)
    set(CMAKE_CXX_STANDARD 17)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
endif()

find_package(Qt6 6.12 REQUIRED COMPONENTS Widgets)

# --- S2+S3+S4：PPI 底图、目标符号层、目标列表/详情（只依赖 Qt Widgets，不依赖 B 的网络库） ---
add_library(radar_ui STATIC radar_view.cpp target_list.cpp target_detail.cpp)
set_target_properties(radar_ui PROPERTIES AUTOMOC ON)
target_include_directories(radar_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(radar_ui PUBLIC Qt6::Widgets)
if(TARGET radar_history_csv)
    add_library(radar_history_ui STATIC history_page.cpp history_page.h history_playback.cpp history_heatmap_view.cpp)
    set_target_properties(radar_history_ui PROPERTIES AUTOMOC ON)
    target_include_directories(radar_history_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(radar_history_ui PUBLIC radar_history_csv Qt6::Widgets PRIVATE Qt6::Concurrent)
    if(MSVC)
        target_compile_options(radar_history_ui PRIVATE /utf-8)
    endif()
endif()
if(MSVC)
    # 源码含中文界面文案，按 UTF-8 编译，避免 C4819 与乱码
    target_compile_options(radar_ui PRIVATE /utf-8)
endif()

# --- S1：适配层（依赖 B 的 radar_network，需先定义该 target） ---
if(TARGET radar_network)
    add_library(radar_ui_adapter STATIC radar_data_adapter.cpp radar_service_host.cpp)
    set_target_properties(radar_ui_adapter PROPERTIES AUTOMOC ON)
    target_include_directories(radar_ui_adapter PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(radar_ui_adapter PUBLIC radar_ui radar_network)
    if(MSVC)
        target_compile_options(radar_ui_adapter PRIVATE /utf-8)
    endif()
endif()

# --- S1.5 验收：双订阅 / 解绑（含排队旧消息）/ 反复关窗（T1~T3） ---
if(BUILD_TESTING AND TARGET radar_network)
    set(ADAPTER_SIGNAL_TEST ${CMAKE_CURRENT_SOURCE_DIR}/../../tests/ui/adapter_signal_test.cpp)
    if(EXISTS ${ADAPTER_SIGNAL_TEST})
        add_executable(adapter_signal_test ${ADAPTER_SIGNAL_TEST})
        target_link_libraries(adapter_signal_test PRIVATE radar_ui_adapter)
        if(MSVC)
            target_compile_options(adapter_signal_test PRIVATE /utf-8)
        endif()
        add_test(NAME ui_adapter_signals COMMAND adapter_signal_test)
        set_tests_properties(ui_adapter_signals PROPERTIES TIMEOUT 150
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()
endif()

# --- Both standalone and integrated builds expose the demo and tests. ---
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    include(CTest)
endif()

add_executable(ppi_demo demo/ppi_demo.cpp)
target_link_libraries(ppi_demo PRIVATE radar_ui)
if(MSVC)
    target_compile_options(ppi_demo PRIVATE /utf-8)
endif()

add_executable(symbol_demo demo/symbol_demo.cpp)
target_link_libraries(symbol_demo PRIVATE radar_ui)
if(MSVC)
    target_compile_options(symbol_demo PRIVATE /utf-8)
endif()

add_executable(target_panel_demo demo/target_panel_demo.cpp)
target_link_libraries(target_panel_demo PRIVATE radar_ui)
if(MSVC)
    target_compile_options(target_panel_demo PRIVATE /utf-8)
endif()

if(BUILD_TESTING)
    set(PPI_GEOMETRY_TEST "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/ui/ppi_geometry_test.cpp")
    add_executable(ppi_geometry_test "${PPI_GEOMETRY_TEST}")
    target_link_libraries(ppi_geometry_test PRIVATE radar_ui)
    add_test(NAME ppi_geometry COMMAND ppi_geometry_test)

    add_executable(ppi_projection_test ../../tests/ui/ppi_projection_test.cpp)
    target_link_libraries(ppi_projection_test PRIVATE radar_ui)
    add_test(NAME ppi_projection COMMAND ppi_projection_test)
    set_tests_properties(ppi_projection PROPERTIES TIMEOUT 10 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    set(SYMBOL_STYLE_TEST "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/ui/symbol_style_test.cpp")
    add_executable(symbol_style_test "${SYMBOL_STYLE_TEST}")
    target_link_libraries(symbol_style_test PRIVATE radar_ui)
    add_test(NAME symbol_style COMMAND symbol_style_test)

    set(TARGET_MODEL_TEST "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/ui/target_model_test.cpp")
    add_executable(target_model_test "${TARGET_MODEL_TEST}")
    target_link_libraries(target_model_test PRIVATE radar_ui)
    if(MSVC)
        target_compile_options(target_model_test PRIVATE /utf-8)
    endif()
    add_test(NAME target_model COMMAND target_model_test)

    add_executable(track_aging_test ../../tests/ui/track_aging_test.cpp)
    target_link_libraries(track_aging_test PRIVATE radar_ui)
    add_test(NAME track_aging COMMAND track_aging_test)
    add_test(NAME target_panel_sync COMMAND target_panel_demo --check-sync)
    set_tests_properties(track_aging target_panel_sync PROPERTIES
        TIMEOUT 10 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
