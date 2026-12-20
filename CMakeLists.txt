cmake_minimum_required(VERSION 3.16)
project(rt_systems_lab LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
add_compile_options(-Wall -Wextra -Wpedantic)

find_package(Threads REQUIRED)

# The reusable library: all the classes live here.
add_library(rtlab
  src/latency_stats.cpp
  src/periodic_task.cpp
  src/telemetry.cpp
  src/tcp.cpp
  src/ipc_pipe.cpp)
target_include_directories(rtlab PUBLIC include)
target_link_libraries(rtlab PUBLIC Threads::Threads)

# One small program per topic.
foreach(app rt_tasks ipc_demo tcp_server tcp_client pubsub_demo)
  add_executable(${app} apps/${app}.cpp)
  target_link_libraries(${app} PRIVATE rtlab)
endforeach()

# Unit tests, run with `ctest` (or `make test`).
enable_testing()
add_executable(unit_tests tests/test_all.cpp)
target_link_libraries(unit_tests PRIVATE rtlab)
add_test(NAME unit_tests COMMAND unit_tests)
