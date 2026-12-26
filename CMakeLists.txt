cmake_minimum_required(VERSION 3.25)
project(DroneExperiment VERSION 1.3.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.12 REQUIRED COMPONENTS Core Network Concurrent)
include(CTest)
add_subdirectory(tools/qt_env_check)

if(BUILD_TESTING)
    find_package(Python3 QUIET COMPONENTS Interpreter)
    if(Python3_FOUND)
        add_test(NAME uzh_leica_conversion
            COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/tests/unit/services/test_convert_uzh_leica.py")
    endif()
endif()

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
if(MSVC)
    target_compile_options(radar_network PRIVATE /utf-8)
endif()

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

add_library(radar_history_csv STATIC
    src/services/history_csv.cpp
    src/services/history_heatmap.cpp
    src/services/history_replay.cpp
    src/services/history_reporting.cpp
    src/services/trajectory_filter.cpp)
target_link_libraries(radar_history_csv PUBLIC radar_models Qt6::Core)
if(MSVC)
    target_compile_options(radar_history_csv PRIVATE /utf-8)
endif()

add_library(radar_coordinates STATIC src/simulation/coordinates.cpp)
target_link_libraries(radar_coordinates PUBLIC radar_models)
target_link_libraries(radar_history_csv PRIVATE radar_coordinates)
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

add_library(radar_course_review STATIC
    src/decision/simulation_review.cpp
    src/decision/review_grouping.cpp
    src/decision/recording_risk.cpp
    src/decision/recording_metrics.cpp
    src/decision/recording_groups.cpp)
add_library(radar_observation STATIC src/services/observation_dataset.cpp src/decision/course_plan.cpp
    src/decision/course_groups.cpp src/decision/course_plan_io.cpp)
target_link_libraries(radar_observation PUBLIC radar_models Qt6::Core PRIVATE radar_simulation_core)
if(MSVC)
    target_compile_options(radar_observation PRIVATE /utf-8)
endif()
target_link_libraries(radar_course_review PUBLIC radar_simulation_core)
add_executable(recording_experiment tools/recording_experiment.cpp)
target_link_libraries(recording_experiment PRIVATE radar_course_review Qt6::Core)
if(WIN32)
    target_link_libraries(recording_experiment PRIVATE psapi)
endif()
if(MSVC)
    target_compile_options(radar_course_review PUBLIC /utf-8)
endif()

if(BUILD_TESTING)
    foreach(case simulation_review review_grouping recording_risk recording_groups)
        add_executable(${case}_test tests/unit/decision/${case}_test.cpp)
        target_link_libraries(${case}_test PRIVATE radar_course_review)
        add_test(NAME course_${case} COMMAND ${case}_test)
    endforeach()
endif()

# C simulation publishing reuses the root protocol, network, and coordinate targets.
add_subdirectory(src/services)

add_library(radar_history_export STATIC src/services/history_simulation_export.cpp)
target_link_libraries(radar_history_export PUBLIC radar_simulation_core PRIVATE radar_history_csv)
if(MSVC)
    target_compile_options(radar_history_export PRIVATE /utf-8)
endif()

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

add_library(command_center_window STATIC
    apps/command_center/command_center_window.cpp
    apps/command_center/course_review_page.cpp
    apps/command_center/observation_page.cpp
    apps/command_center/plan_panel.cpp
    apps/command_center/recording_assessment_page.cpp
    apps/command_center/simulation_panel.cpp
    apps/command_center/workspace_page_controls.cpp
    apps/command_center/workspace_tools.cpp
    apps/command_center/guide_progress.cpp
    apps/command_center/simulation_panel.h)
set_target_properties(command_center_window PROPERTIES AUTOMOC ON)
qt_add_resources(command_center_window "workbench_guide"
    PREFIX "/guide" BASE "docs/testing" FILES docs/testing/manual-test-cases.md docs/testing/first-run.md)
qt_add_resources(command_center_window "workbench_examples"
    PREFIX "/guide" BASE "data/samples" FILES data/samples/course-check.csv
           data/samples/course-check.tsv data/samples/course-invalid-duplicate.csv)
qt_add_resources(command_center_window "workbench_brand"
    PREFIX "/workbench" BASE "packaging/linux" FILES packaging/linux/ouc-radar-workbench.png)
qt_add_resources(command_center_window "workbench_controls"
    PREFIX "/workbench" BASE "packaging" FILES packaging/up.png packaging/down.png)
if(WIN32)
    target_link_libraries(command_center_window PRIVATE dwmapi)
endif()
target_include_directories(command_center_window PUBLIC apps/command_center)
target_link_libraries(command_center_window PUBLIC radar_models radar_ui_adapter
    radar_config_ui radar_config_udp_adapter radar_history_ui
    PRIVATE radar_history_export radar_course_review radar_observation Qt6::Concurrent)
add_executable(CommandCenter apps/command_center/main.cpp)
target_link_libraries(CommandCenter PRIVATE command_center_window)
if(WIN32)
    set_target_properties(CommandCenter PROPERTIES WIN32_EXECUTABLE TRUE)
    foreach(program IN ITEMS CommandCenter RadarSimulator)
        target_sources(${program} PRIVATE packaging/windows/command_center.rc)
        target_compile_definitions(${program} PRIVATE
            RADAR_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
            RADAR_VERSION_MINOR=${PROJECT_VERSION_MINOR}
            RADAR_VERSION_PATCH=${PROJECT_VERSION_PATCH}
            RADAR_PROGRAM="${program}")
    endforeach()
endif()
function(radar_history_examples target)
    qt_add_resources(${target} "history_examples"
        PREFIX "/history"
        BASE "data/samples"
        FILES data/samples/ngsim/us101.csv data/samples/ngsim/README.md
              data/samples/uzh-fpv/uzh-leica-indoor-forward-3.csv data/samples/uzh-fpv/README.md
              data/samples/overhead-crossing.csv data/samples/history-template.csv
              data/samples/track-observation-template.csv)
endfunction()
radar_history_examples(CommandCenter)

target_compile_definitions(CommandCenter PRIVATE RADAR_VERSION="${PROJECT_VERSION}")
target_compile_definitions(RadarSimulator PRIVATE RADAR_VERSION="${PROJECT_VERSION}")
if(APPLE)
    set_target_properties(CommandCenter PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_GUI_IDENTIFIER cn.edu.ouc.RadarWorkbench
        MACOSX_BUNDLE_ICON_FILE OUCRadarWorkbench.icns
        MACOSX_BUNDLE_BUNDLE_NAME "OUC Radar Workbench"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}")
    install(TARGETS CommandCenter BUNDLE DESTINATION .)
    install(TARGETS RadarSimulator RUNTIME DESTINATION CommandCenter.app/Contents/MacOS)
elseif(UNIX)
    include(GNUInstallDirs)
    install(TARGETS CommandCenter RadarSimulator RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
    option(RADAR_DEPLOY_QT "Install Qt beside the Linux applications" OFF)
    if(RADAR_DEPLOY_QT)
        set_target_properties(CommandCenter RadarSimulator PROPERTIES
            INSTALL_RPATH "$ORIGIN/../${CMAKE_INSTALL_LIBDIR}")
        qt_generate_deploy_app_script(
            TARGET CommandCenter
            OUTPUT_SCRIPT radar_deploy_script
            NO_TRANSLATIONS
            EXCLUDE_PLUGIN_TYPES generic iconengines imageformats networkinformation tls)
        install(SCRIPT "${radar_deploy_script}")
    endif()
else()
    install(TARGETS CommandCenter RadarSimulator RUNTIME DESTINATION .)
endif()
if(MSVC)
    target_compile_options(command_center_window PRIVATE /utf-8)
endif()

if(BUILD_TESTING)
    add_executable(course_plan_test tests/unit/decision/course_plan_test.cpp)
    target_link_libraries(course_plan_test PRIVATE radar_observation)
    add_test(NAME course_plan COMMAND course_plan_test)
    add_executable(course_comparison tools/course_comparison/main.cpp)
    target_link_libraries(course_comparison PRIVATE radar_observation)
    add_test(NAME course_comparison COMMAND course_comparison "${CMAKE_CURRENT_BINARY_DIR}/course-results")
    set_tests_properties(course_comparison PROPERTIES TIMEOUT 45)
    add_executable(observation_csv_test tests/unit/services/observation_csv_test.cpp)
    target_link_libraries(observation_csv_test PRIVATE radar_observation)
    add_test(NAME observation_csv COMMAND observation_csv_test)
    add_executable(course_file_workflow_test tests/integration/services/course_file_workflow_test.cpp)
    target_link_libraries(course_file_workflow_test PRIVATE radar_observation)
    add_test(NAME course_file_workflow COMMAND course_file_workflow_test "${CMAKE_CURRENT_SOURCE_DIR}/data/samples")
    add_executable(course_plan_restore_test tests/integration/services/course_plan_restore_test.cpp)
    target_link_libraries(course_plan_restore_test PRIVATE radar_observation)
    if(MSVC)
        target_compile_options(course_plan_restore_test PRIVATE /utf-8)
    endif()
    add_test(NAME course_plan_restore COMMAND course_plan_restore_test "${CMAKE_CURRENT_SOURCE_DIR}/data/samples")
    add_executable(observation_workspace_test tests/ui/observation_workspace_test.cpp)
    target_link_libraries(observation_workspace_test PRIVATE command_center_window radar_observation)
    if(MSVC)
        target_compile_options(observation_workspace_test PRIVATE /utf-8)
    endif()
    if(WIN32)
        target_link_libraries(observation_workspace_test PRIVATE psapi)
    endif()
    add_test(NAME observation_workspace COMMAND observation_workspace_test)
    set_tests_properties(observation_workspace PROPERTIES TIMEOUT 35 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    foreach(rows 1000 10000 100000 500000)
        add_test(NAME observation_benchmark_${rows} COMMAND observation_workspace_test ${rows})
        set_tests_properties(observation_benchmark_${rows} PROPERTIES TIMEOUT 35 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endforeach()

    add_executable(local_system_test tests/integration/services/local_system_test.cpp)
    target_link_libraries(local_system_test PRIVATE command_center_window)
    if(MSVC)
        target_compile_options(local_system_test PRIVATE /utf-8)
    endif()
    add_dependencies(local_system_test RadarSimulator)
    add_test(NAME local_system COMMAND local_system_test $<TARGET_FILE:RadarSimulator>)
    set_tests_properties(local_system PROPERTIES TIMEOUT 55 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(workbench_lifecycle_test tests/integration/services/workbench_lifecycle_test.cpp)
    target_link_libraries(workbench_lifecycle_test PRIVATE command_center_window)
    add_dependencies(workbench_lifecycle_test CommandCenter RadarSimulator)
    if(MSVC)
        target_compile_options(workbench_lifecycle_test PRIVATE /utf-8)
    endif()
    add_test(NAME workbench_lifecycle COMMAND workbench_lifecycle_test $<TARGET_FILE:CommandCenter>)
    # This test owns the default instance lock and repeatedly releases/rebinds several UDP ports.
    set_tests_properties(workbench_lifecycle PROPERTIES RUN_SERIAL TRUE TIMEOUT 60
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(workspace_tools_test tests/ui/workspace_tools_test.cpp)
    radar_history_examples(workspace_tools_test)
    target_link_libraries(workspace_tools_test PRIVATE command_center_window)
    target_compile_definitions(workspace_tools_test PRIVATE RADAR_VERSION="${PROJECT_VERSION}")
    if(MSVC)
        target_compile_options(workspace_tools_test PRIVATE /utf-8)
    endif()
    add_test(NAME workspace_tools COMMAND workspace_tools_test "${CMAKE_CURRENT_SOURCE_DIR}/docs/testing/feature-inventory.md")
    set_tests_properties(workspace_tools PROPERTIES TIMEOUT 40 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(guide_progress_test tests/ui/guide_progress_test.cpp)
    radar_history_examples(guide_progress_test)
    target_link_libraries(guide_progress_test PRIVATE command_center_window)
    target_compile_definitions(guide_progress_test PRIVATE RADAR_VERSION="${PROJECT_VERSION}")
    if(MSVC)
        target_compile_options(guide_progress_test PRIVATE /utf-8)
    endif()
    add_test(NAME guide_progress COMMAND guide_progress_test)
    set_tests_properties(guide_progress PROPERTIES TIMEOUT 35 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(workspace_test tests/ui/workspace_test.cpp)
    target_link_libraries(workspace_test PRIVATE command_center_window)
    if(MSVC)
        target_compile_options(workspace_test PRIVATE /utf-8)
    endif()
    add_dependencies(workspace_test RadarSimulator)
    add_test(NAME workspace COMMAND workspace_test)
    set_tests_properties(workspace PROPERTIES TIMEOUT 35 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(course_review_workspace_test tests/ui/course_review_workspace_test.cpp)
    target_link_libraries(course_review_workspace_test PRIVATE command_center_window)
    if(MSVC)
        target_compile_options(course_review_workspace_test PRIVATE /utf-8)
    endif()
    add_test(NAME course_review_workspace COMMAND course_review_workspace_test)
    set_tests_properties(course_review_workspace PROPERTIES TIMEOUT 20 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(recording_assessment_workspace_test tests/ui/recording_assessment_workspace_test.cpp)
    target_link_libraries(recording_assessment_workspace_test PRIVATE command_center_window)
    if(MSVC)
        target_compile_options(recording_assessment_workspace_test PRIVATE /utf-8)
    endif()
    add_test(NAME recording_assessment_workspace COMMAND recording_assessment_workspace_test)
    set_tests_properties(recording_assessment_workspace PROPERTIES TIMEOUT 25 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(history_csv_test tests/unit/services/history_csv_test.cpp)
    target_link_libraries(history_csv_test PRIVATE radar_history_csv radar_history_export)
    add_test(NAME history_csv COMMAND history_csv_test)

    add_executable(history_replay_test tests/unit/services/history_replay_test.cpp)
    target_link_libraries(history_replay_test PRIVATE radar_history_csv)
    add_test(NAME history_replay COMMAND history_replay_test)

    add_executable(history_heatmap_test tests/unit/services/history_heatmap_test.cpp)
    target_link_libraries(history_heatmap_test PRIVATE radar_history_csv)
    add_test(NAME history_heatmap COMMAND history_heatmap_test)

    add_executable(history_heatmap_ui_test tests/ui/history_heatmap_ui_test.cpp)
    target_link_libraries(history_heatmap_ui_test PRIVATE command_center_window)
    if(MSVC)
        target_compile_options(history_heatmap_ui_test PRIVATE /utf-8)
    endif()
    radar_history_examples(history_heatmap_ui_test)
    add_test(NAME history_heatmap_ui COMMAND history_heatmap_ui_test)
    set_tests_properties(history_heatmap_ui PROPERTIES TIMEOUT 25 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(history_experiment tools/history_experiment.cpp)
    target_link_libraries(history_experiment PRIVATE radar_history_csv radar_history_export)

    add_executable(history_benchmark tests/ui/history_benchmark.cpp)
    target_link_libraries(history_benchmark PRIVATE radar_history_ui)
    if(WIN32)
        target_link_libraries(history_benchmark PRIVATE psapi)
    endif()
    foreach(rows 10000 50000 100000)
        add_test(NAME history_benchmark_${rows} COMMAND history_benchmark ${rows})
        set_tests_properties(history_benchmark_${rows} PROPERTIES TIMEOUT 25 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endforeach()

    add_executable(history_workspace_test tests/ui/history_workspace_test.cpp)
    target_link_libraries(history_workspace_test PRIVATE command_center_window)
    if(MSVC)
        target_compile_options(history_workspace_test PRIVATE /utf-8)
    endif()
    radar_history_examples(history_workspace_test)
    add_test(NAME history_workspace COMMAND history_workspace_test)
    set_tests_properties(history_workspace PROPERTIES TIMEOUT 25 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

# A remains a separate offline classroom-fixture experiment.
add_subdirectory(tools/threat_assessment_check)
