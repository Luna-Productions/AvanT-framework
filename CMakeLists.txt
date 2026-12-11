cmake_minimum_required(VERSION 3.20...4.5)

project(AvanT
  VERSION 0.4.0
  DESCRIPTION "The AHNR artificial hardware engine of the Luna Productions ecosystem"
  HOMEPAGE_URL "https://github.com/Luna-Productions/AvanT-framework"
  LANGUAGES CXX
)

set(AVANT_CAPI_ABI_VERSION 1)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
find_package(Threads REQUIRED)

option(AVANT_BUILD_TESTS "Build AvanT engine tests" ON)
option(AVANT_BUILD_PYTHON "Build the optional pybind11 Python extension" OFF)
option(AVANT_BUILD_CAPI "Build the versioned C ABI shared library" ON)
option(AVANT_BUILD_BENCHMARKS "Build the benchmark harness" OFF)
option(AVANT_INSTALL_NATIVE "Install native libraries and headers" ON)
option(AVANT_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

if(AVANT_BUILD_PYTHON OR AVANT_BUILD_CAPI)
  set(CMAKE_POSITION_INDEPENDENT_CODE ON)
endif()

function(avant_set_warnings target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4)
    if(AVANT_WARNINGS_AS_ERRORS)
      target_compile_options(${target} PRIVATE /WX)
    endif()
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    if(AVANT_WARNINGS_AS_ERRORS)
      target_compile_options(${target} PRIVATE -Werror)
    endif()
  endif()
endfunction()

set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(avant_core
  src/core/json.cpp
  src/core/status.cpp
  src/core/time.cpp
)
add_library(AvanT::core ALIAS avant_core)
set_target_properties(avant_core PROPERTIES EXPORT_NAME core)
target_compile_features(avant_core PUBLIC cxx_std_20)
target_include_directories(avant_core
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
avant_set_warnings(avant_core)

add_library(avant_hardware
  src/hardware/cgroup.cpp
  src/hardware/cpu.cpp
  src/hardware/gpu.cpp
  src/hardware/capabilities.cpp
)
add_library(AvanT::hardware ALIAS avant_hardware)
set_target_properties(avant_hardware PROPERTIES EXPORT_NAME hardware)
target_link_libraries(avant_hardware PUBLIC avant_core)
avant_set_warnings(avant_hardware)

add_library(avant_runtime
  src/memory/host_memory.cpp
  src/runtime/execution.cpp
  src/runtime/reservation.cpp
)
add_library(AvanT::runtime ALIAS avant_runtime)
set_target_properties(avant_runtime PROPERTIES EXPORT_NAME runtime)
target_link_libraries(avant_runtime PUBLIC avant_hardware Threads::Threads)
avant_set_warnings(avant_runtime)

add_library(avant_compute
  src/compute/tensor.cpp
  src/compute/operations.cpp
  src/compute/graph.cpp
)
add_library(AvanT::compute ALIAS avant_compute)
set_target_properties(avant_compute PROPERTIES EXPORT_NAME compute)
target_link_libraries(avant_compute PUBLIC avant_runtime avant_core)
avant_set_warnings(avant_compute)

add_library(avant_scheduler
  src/scheduler/planner.cpp
  src/scheduler/registry.cpp
  src/scheduler/request.cpp
)
add_library(AvanT::scheduler ALIAS avant_scheduler)
set_target_properties(avant_scheduler PROPERTIES EXPORT_NAME scheduler)
target_link_libraries(avant_scheduler PUBLIC avant_hardware avant_compute)
avant_set_warnings(avant_scheduler)

add_library(avant_fabric
  src/fabric/fabric.cpp
)
add_library(AvanT::fabric ALIAS avant_fabric)
set_target_properties(avant_fabric PROPERTIES EXPORT_NAME fabric)
target_link_libraries(avant_fabric PUBLIC avant_hardware avant_scheduler)
avant_set_warnings(avant_fabric)

add_library(avant_device
  src/device/model.cpp
  src/device/profiles.cpp
  src/device/builder.cpp
)
add_library(AvanT::device ALIAS avant_device)
set_target_properties(avant_device PROPERTIES EXPORT_NAME device)
target_link_libraries(avant_device PUBLIC avant_fabric avant_scheduler)
avant_set_warnings(avant_device)

add_library(avant_construction
  src/construction/spec.cpp
  src/construction/compiler.cpp
  src/construction/backend.cpp
  src/construction/runtime.cpp
)
add_library(AvanT::construction ALIAS avant_construction)
set_target_properties(avant_construction PROPERTIES EXPORT_NAME construction)
target_link_libraries(avant_construction PUBLIC avant_device avant_runtime avant_compute)
avant_set_warnings(avant_construction)

add_library(avant_evolution
  src/evolution/engine.cpp
)
add_library(AvanT::evolution ALIAS avant_evolution)
set_target_properties(avant_evolution PROPERTIES EXPORT_NAME evolution)
target_link_libraries(avant_evolution PUBLIC avant_construction)
avant_set_warnings(avant_evolution)

add_library(avant_ahr
  src/ahr/machine.cpp
  src/ahr/engine.cpp
)
add_library(AvanT::ahr ALIAS avant_ahr)
set_target_properties(avant_ahr PROPERTIES EXPORT_NAME ahr)
target_link_libraries(avant_ahr PUBLIC avant_construction avant_device
  avant_fabric avant_runtime avant_compute avant_scheduler)
avant_set_warnings(avant_ahr)

if(AVANT_BUILD_BENCHMARKS)
  add_executable(avant_bench benchmarks/bench_main.cpp)
  target_link_libraries(avant_bench PRIVATE avant_ahr)
  target_compile_features(avant_bench PRIVATE cxx_std_20)
  avant_set_warnings(avant_bench)
endif()

if(AVANT_BUILD_PYTHON)
  find_package(pybind11 CONFIG REQUIRED)
  pybind11_add_module(avant_python MODULE
    python/src/module.cpp
    python/src/bind_version.cpp
    python/src/bind_discovery.cpp
    python/src/bind_architecture.cpp
    python/src/bind_ahr.cpp
    python/src/bind_compute.cpp
    python/src/bind_runtime.cpp
    python/src/bind_evolution.cpp
  )
  set_target_properties(avant_python PROPERTIES OUTPUT_NAME "_avant")
  target_link_libraries(avant_python PRIVATE avant_evolution avant_ahr)
  target_compile_features(avant_python PRIVATE cxx_std_20)
  avant_set_warnings(avant_python)
  install(TARGETS avant_python
    LIBRARY DESTINATION avant
    RUNTIME DESTINATION avant
  )
endif()

if(AVANT_BUILD_CAPI)
  add_library(avant_capi SHARED src/capi/avant_capi.cpp)
  add_library(AvanT::capi ALIAS avant_capi)
  set_target_properties(avant_capi PROPERTIES
    EXPORT_NAME capi
    OUTPUT_NAME avant
    VERSION ${PROJECT_VERSION}
    SOVERSION ${AVANT_CAPI_ABI_VERSION}
  )
  target_compile_definitions(avant_capi
    PRIVATE AVANT_CAPI_BUILD AVANT_CAPI_SHARED
    PUBLIC AVANT_CAPI_SHARED
  )
  target_link_libraries(avant_capi PRIVATE avant_ahr)
  target_include_directories(avant_capi
    PUBLIC
      $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
      $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
  )
  avant_set_warnings(avant_capi)
endif()

if(AVANT_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

if(AVANT_INSTALL_NATIVE)
  set(AVANT_INSTALL_TARGETS avant_core avant_hardware avant_runtime
    avant_compute avant_scheduler avant_fabric avant_device avant_construction
    avant_evolution avant_ahr)
  if(AVANT_BUILD_CAPI)
    list(APPEND AVANT_INSTALL_TARGETS avant_capi)
  endif()
  install(TARGETS ${AVANT_INSTALL_TARGETS}
    EXPORT AvanTTargets
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  )
  install(DIRECTORY include/avant DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
  install(EXPORT AvanTTargets
    FILE AvanTTargets.cmake
    NAMESPACE AvanT::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/AvanT
  )

  configure_package_config_file(
    cmake/AvanTConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/AvanTConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/AvanT
  )
  write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/AvanTConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMinorVersion
  )
  install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/AvanTConfig.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/AvanTConfigVersion.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/AvanT
  )
endif()
