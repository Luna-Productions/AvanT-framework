# Copyright 2026 Neko AI
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.28)

project(AvanT VERSION 0.1.0 LANGUAGES CXX)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(AvanTWarnings)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# AvanT does not use C++20 modules. Disabling the scan keeps CMake from adding
# -fmodules-ts, which makes GCC 15 compile libstdc++'s own std.cc under our
# warning flags and fail on -Wundef inside the standard library.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

option(AVANT_BUILD_TESTS "Build the test suite" ON)
option(AVANT_BUILD_EXAMPLES "Build examples" ON)
option(AVANT_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
set(AVANT_SANITIZE "none" CACHE STRING "Sanitizer to enable: none, address, thread")
set_property(CACHE AVANT_SANITIZE PROPERTY STRINGS none address thread)

find_package(Git QUIET)
set(AVANT_GIT_REVISION "unknown")
if(Git_FOUND)
  execute_process(
    COMMAND "${GIT_EXECUTABLE}" rev-parse --short=12 HEAD
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    OUTPUT_VARIABLE AVANT_GIT_REVISION
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET)
  if(AVANT_GIT_REVISION STREQUAL "")
    set(AVANT_GIT_REVISION "unknown")
  endif()
endif()

# core: fundamental types, errors, capability ledger and report serialization.
add_library(avant_core
  core/src/version.cpp
  core/src/error.cpp
  core/src/capability.cpp
  core/src/device_types.cpp
  core/src/report.cpp)
add_library(avant::core ALIAS avant_core)
target_include_directories(avant_core PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_definitions(avant_core PRIVATE
  AVANT_BUILD_TYPE="$<CONFIG>"
  AVANT_GIT_REVISION="${AVANT_GIT_REVISION}")
avant_configure_target(avant_core)

# compute: hardware-independent resource model plus the host probe.
add_library(avant_compute
  compute/src/device_catalog.cpp
  compute/src/host_probe.cpp)
add_library(avant::compute ALIAS avant_compute)
target_link_libraries(avant_compute PUBLIC avant_core)
avant_configure_target(avant_compute)

# backends: runtime discovery of vendor drivers, no link-time SDK dependency.
add_library(avant_backends
  backends/src/dynamic_library.cpp
  backends/src/cuda_probe.cpp
  backends/src/hip_probe.cpp
  backends/src/vulkan_probe.cpp
  backends/src/probes.cpp)
add_library(avant::backends ALIAS avant_backends)
target_link_libraries(avant_backends PUBLIC avant_compute ${CMAKE_DL_LIBS})
avant_configure_target(avant_backends)

# runtime: session lifecycle over discovery.
add_library(avant_runtime runtime/src/session.cpp)
add_library(avant::runtime ALIAS avant_runtime)
target_link_libraries(avant_runtime PUBLIC avant_backends avant_core)
avant_configure_target(avant_runtime)

add_executable(avant_probe tools/avant_probe/main.cpp)
target_link_libraries(avant_probe PRIVATE avant_runtime)
avant_configure_target(avant_probe)

if(AVANT_BUILD_EXAMPLES)
  add_executable(avant_example_host_report examples/host_report.cpp)
  target_link_libraries(avant_example_host_report PRIVATE avant_runtime)
  avant_configure_target(avant_example_host_report)
endif()

if(AVANT_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
