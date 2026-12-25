cmake_minimum_required(VERSION 3.31)
project(dpqossim2026 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(sim2026
    src/types.cpp
    src/rng.cpp
    src/statistics.cpp
    src/batch_stats.cpp
    src/event_queue.cpp
    src/device.cpp
    src/devices.cpp
    src/generator.cpp
    src/simulation.cpp
    src/scenario.cpp
)
target_include_directories(sim2026 PUBLIC include)
target_compile_options(sim2026 PRIVATE -Wall -Wextra -Wpedantic -Werror)

add_executable(dpqossim2026 src/main.cpp)
target_link_libraries(dpqossim2026 PRIVATE sim2026)

add_executable(custom_service_time examples/custom_service_time.cpp)
target_link_libraries(custom_service_time PRIVATE sim2026)
target_compile_options(custom_service_time PRIVATE -Wall -Wextra -Wpedantic -Werror)

enable_testing()
add_subdirectory(tests)
