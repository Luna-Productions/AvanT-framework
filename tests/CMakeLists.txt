# Copyright 2026 Neko AI
# SPDX-License-Identifier: Apache-2.0
add_library(avant_test_support STATIC support/test_harness.cpp)
target_include_directories(avant_test_support PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/support")
avant_configure_target(avant_test_support)

function(avant_add_test_executable name)
  add_executable(${name} ${ARGN})
  target_link_libraries(${name} PRIVATE
    avant_test_support
    avant_runtime
    avant_backends
    avant_compute
    avant_core)
  avant_configure_target(${name})
endfunction()

avant_add_test_executable(avant_core_tests
  test_version.cpp
  test_error.cpp
  test_capability.cpp
  test_report.cpp)
target_compile_definitions(avant_core_tests PRIVATE
  AVANT_DOCS_DIR="${PROJECT_SOURCE_DIR}/docs")

avant_add_test_executable(avant_compute_tests
  test_device_catalog.cpp
  test_host.cpp)

avant_add_test_executable(avant_backends_tests test_backends.cpp)

avant_add_test_executable(avant_runtime_tests test_session.cpp)

# One CTest case per behaviour. Names are referenced by capability evidence
# strings in core/src/capability.cpp, so they must stay stable.
add_test(NAME core.version_string COMMAND avant_core_tests core.version_string)
add_test(NAME error.result_and_format COMMAND avant_core_tests error.result_and_format)
add_test(NAME capability.ledger_invariants
  COMMAND avant_core_tests capability.ledger_invariants)
add_test(NAME capability.docs_in_sync COMMAND avant_core_tests capability.docs_in_sync)
add_test(NAME report.json_escaping COMMAND avant_core_tests report.json_escaping)
add_test(NAME report.text_sections COMMAND avant_core_tests report.text_sections)

add_test(NAME device_catalog.rejects_overcommit
  COMMAND avant_compute_tests device_catalog.rejects_overcommit)
add_test(NAME device_catalog.isolation_required
  COMMAND avant_compute_tests device_catalog.isolation_required)
add_test(NAME host.topology_linux COMMAND avant_compute_tests host.topology_linux)
add_test(NAME host.memory_linux COMMAND avant_compute_tests host.memory_linux)
add_test(NAME host.partial_requires_notes COMMAND avant_compute_tests host.partial_requires_notes)

add_test(NAME backends.default_set COMMAND avant_backends_tests backends.default_set)
add_test(NAME backends.cuda_absent_reports_unavailable
  COMMAND avant_backends_tests backends.cuda_absent_reports_unavailable)
add_test(NAME backends.hip_absent_reports_unavailable
  COMMAND avant_backends_tests backends.hip_absent_reports_unavailable)
add_test(NAME backends.vulkan_presence_only
  COMMAND avant_backends_tests backends.vulkan_presence_only)

add_test(NAME session.lifecycle COMMAND avant_runtime_tests session.lifecycle)

find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
  add_test(NAME cli.json_schema
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/cli/validate_json.py"
            $<TARGET_FILE:avant_probe>)
endif()
