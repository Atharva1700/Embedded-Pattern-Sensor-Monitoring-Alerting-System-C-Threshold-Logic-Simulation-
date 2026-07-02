cmake_minimum_required(VERSION 3.16)
project(sensor_monitor CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra")

include_directories(include)

# Core library: threshold detection, alert arbitration, config parsing.
add_library(sensor_monitor_lib
    src/types.cpp
    src/threshold_detector.cpp
    src/alert_manager.cpp
    src/config_loader.cpp
)
target_include_directories(sensor_monitor_lib PUBLIC include)

# CLI binary used both standalone and by the Python simulation harness.
add_executable(sensor_monitor src/main.cpp)
target_link_libraries(sensor_monitor PRIVATE sensor_monitor_lib)

# --- Tests -------------------------------------------------------------
enable_testing()

add_executable(unit_tests tests/cpp/test_threshold_detector.cpp)
target_link_libraries(unit_tests PRIVATE sensor_monitor_lib)
add_test(NAME unit_tests COMMAND unit_tests)
