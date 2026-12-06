add_executable(avant_tests test_main.cpp)
target_link_libraries(avant_tests PRIVATE avant_scheduler avant_runtime avant_fabric
  avant_device avant_construction avant_evolution avant_cli_logo)

add_test(NAME avant_tests COMMAND avant_tests)
add_test(NAME avant_doctor_json COMMAND avant doctor --json)
set_tests_properties(avant_doctor_json PROPERTIES
  PASS_REGULAR_EXPRESSION "avant.capabilities/v1"
)
add_test(NAME avant_fabric_json COMMAND avant fabric --json)
set_tests_properties(avant_fabric_json PROPERTIES
  PASS_REGULAR_EXPRESSION "avant.fabric/v1"
)
add_test(NAME avant_plan_json COMMAND avant plan --cpu-cores 1 --ram-mb 64 --json)
set_tests_properties(avant_plan_json PROPERTIES
  PASS_REGULAR_EXPRESSION "avant.plan/v1"
)
add_test(NAME avant_run_json COMMAND avant run --matrix-size 32 --threads 1 --json)
set_tests_properties(avant_run_json PROPERTIES
  PASS_REGULAR_EXPRESSION "avant.execution/v1"
)
add_test(NAME avant_help COMMAND avant help plan)
set_tests_properties(avant_help PROPERTIES
  PASS_REGULAR_EXPRESSION "Usage: avant plan"
)
add_test(NAME avant_version COMMAND avant version)
set_tests_properties(avant_version PROPERTIES
  PASS_REGULAR_EXPRESSION "AvanT 0.3.0"
)
add_test(NAME avant_completion_bash COMMAND avant completion bash)
set_tests_properties(avant_completion_bash PROPERTIES
  PASS_REGULAR_EXPRESSION "_avant"
)
add_test(NAME avant_plan_gpu_rejected COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=plan,--cpu-cores,1,--ram-mb,64,--gpu-count,1,--vram-mb,1024
  -DEXPECTED_EXIT=2
  -DEXPECTED_REGEX=infeasible
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_plan_usage_error COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=plan,--cpu-cores,1,--json
  -DEXPECTED_EXIT=64
  -DEXPECTED_REGEX=avant.error/v1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_plan_workload_rejected COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=plan,--cpu-cores,1,--ram-mb,64,--workload,pytorch-training
  -DEXPECTED_EXIT=2
  "-DEXPECTED_REGEX=not registered"
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_plan_framework_json COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=plan,--cpu-cores,1,--ram-mb,64,--framework,native-cli,--json
  -DEXPECTED_REGEX=native-cli
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_root_help_piped COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=
  -DEXPECTED_REGEX=AvanT Compute Framework
  -DEXPECTED_ABSENT=____>
  -DEXPECTED_NO_ANSI=1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)

add_test(NAME avant_logo COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=--logo
  -DEXPECTED_REGEX=____>
  -DEXPECTED_NO_ANSI=1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_logo_compact COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=--logo
  -DEXPECTED_REGEX=___>
  -DEXPECTED_NO_ANSI=1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
set_tests_properties(avant_logo_compact PROPERTIES ENVIRONMENT "COLUMNS=40")

add_test(NAME avant_logo_json_rejected COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=--logo,--json
  -DEXPECTED_EXIT=64
  -DEXPECTED_REGEX=cannot be combined
  -DEXPECTED_ABSENT=____>
  -DEXPECTED_NO_ANSI=1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)

add_test(NAME avant_default_monochrome COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=plan,--cpu-cores,1,--ram-mb,64
  -DEXPECTED_REGEX=Plan decision
  -DEXPECTED_NO_ANSI=1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)

add_test(NAME avant_no_color COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=plan,--cpu-cores,1,--ram-mb,64,--no-color
  "-DEXPECTED_REGEX=Plan decision"
  -DEXPECTED_ABSENT=36m
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)

add_test(NAME avant_doctor_cpu_kernel COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=doctor,--json
  -DEXPECTED_REGEX=cpu-kernel
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_doctor_effective_capacity COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=doctor,--json
  -DEXPECTED_REGEX=effective_available_bytes
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_fabric_effective_capacity COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=fabric,--json
  -DEXPECTED_REGEX=reservation_scope
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_plan_request_json COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=plan,--request,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/request-v1.json,--json
  -DEXPECTED_REGEX=effective_cpu_cores
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_plan_request_conflicting_options COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=plan,--request,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/request-v1.json,--cpu-cores,1,--json
  -DEXPECTED_EXIT=64
  -DEXPECTED_REGEX=avant.error/v1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_run_timeout_json COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=run,--matrix-size,2048,--threads,1,--timeout-ms,1,--json
  -DEXPECTED_EXIT=3
  -DEXPECTED_REGEX=timed_out
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_plan_request_unknown_schema COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=plan,--request,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/request-v2.json,--json
  -DEXPECTED_EXIT=64
  -DEXPECTED_REGEX=avant.request/v1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)

add_test(NAME avant_version_json COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=version,--json
  -DEXPECTED_REGEX=avant.version/v1
  -DEXPECTED_NO_ANSI=1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_help_unknown COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=help,unknown
  -DEXPECTED_EXIT=64
  -DEXPECTED_REGEX=unknown.command
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_help_json_rejected COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=help,--json
  -DEXPECTED_EXIT=64
  -DEXPECTED_REGEX=avant.error/v1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_completion_json_rejected COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=completion,--json,bash
  -DEXPECTED_EXIT=64
  -DEXPECTED_REGEX=avant.error/v1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_doctor_extra_args COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=doctor,extra
  -DEXPECTED_EXIT=64
  -DEXPECTED_REGEX=does not accept
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_fabric_extra_args COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=fabric,extra
  -DEXPECTED_EXIT=64
  -DEXPECTED_REGEX=unexpected.fabric.argument
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_plan_request_equals COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=plan,--request=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/request-v1.json,--json
  -DEXPECTED_REGEX=avant.plan/v1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_plan_request_with_workload COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=plan,--request,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/request-v1.json,--workload,cpu-matmul
  -DEXPECTED_EXIT=64
  -DEXPECTED_REGEX=cannot be combined
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_plan_duplicate_request COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=plan,--request,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/request-v1.json,--request,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/request-v1.json
  -DEXPECTED_EXIT=64
  -DEXPECTED_REGEX=only be specified once
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_plan_zero_ram COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=plan,--cpu-cores,1,--ram-gb,0
  -DEXPECTED_EXIT=64
  -DEXPECTED_REGEX=greater than zero
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_run_zero_ram COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=run,--ram-mb,0
  -DEXPECTED_EXIT=64
  -DEXPECTED_REGEX=greater than zero
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_logo_with_command COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=--logo,doctor
  -DEXPECTED_EXIT=64
  -DEXPECTED_REGEX=cannot be combined
  -DEXPECTED_ABSENT=____>
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)

add_test(NAME avant_plan_request_stdin COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=plan,--request,-,--json
  -DSTDIN_FILE=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/request-v1.json
  -DEXPECTED_REGEX=avant.plan/v1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_run_duplicate_option COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=run,--threads,1,--threads,2
  -DEXPECTED_EXIT=64
  -DEXPECTED_REGEX=only be specified once
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)

add_test(NAME avant_no_command_json COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=--json
  -DEXPECTED_EXIT=64
  -DEXPECTED_REGEX=no.command.specified
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)

add_test(NAME avant_global_version_json COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=--version,--json
  -DEXPECTED_REGEX=avant.version/v1
  -DEXPECTED_NO_ANSI=1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)

add_test(NAME avant_fabric_create_json COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=fabric,create,--spec,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/hardware-v1.json,--json
  -DEXPECTED_REGEX=avant.hardware/v1
  -DEXPECTED_NO_ANSI=1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_fabric_spec_text COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=fabric,--spec,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/hardware-v1.json
  "-DEXPECTED_REGEX=simulated"
  -DEXPECTED_NO_ANSI=1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_fabric_create_requires_spec COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=fabric,create
  -DEXPECTED_EXIT=64
  -DEXPECTED_REGEX=requires.--spec
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_fabric_bad_schema COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=fabric,create,--spec,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/hardware-v2.json,--json
  -DEXPECTED_EXIT=64
  -DEXPECTED_REGEX=avant.hardware/v1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_fabric_overcommit COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=fabric,create,--spec,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/hardware-overcommit.json
  -DEXPECTED_EXIT=2
  -DEXPECTED_REGEX=exceeds.measured.capacity
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_fabric_create_stdin COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=fabric,create,--spec,-,--json
  -DSTDIN_FILE=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/hardware-v1.json
  -DEXPECTED_REGEX=avant.hardware/v1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)

add_test(NAME avant_hardware_json COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,--json
  -DEXPECTED_REGEX=avant.device/v1
  -DEXPECTED_NO_ANSI=1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_hardware_profiles_json COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,profiles,--json
  -DEXPECTED_REGEX=avant.profile/v1
  -DEXPECTED_NO_ANSI=1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_hardware_build_json COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,build,--profile,inference,--cpu-cores,1,--ram-mb,64,--json
  -DEXPECTED_REGEX=avant.build/v1
  -DEXPECTED_NO_ANSI=1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_hardware_training_rejected COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,build,--profile,training,--json
  -DEXPECTED_EXIT=2
  "-DEXPECTED_REGEX=accelerator"
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_hardware_gpu_rejected COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,build,--profile,general,--gpu-count,1,--json
  -DEXPECTED_EXIT=2
  "-DEXPECTED_REGEX=no GPU backend"
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_hardware_invalid_profile COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,build,--profile,missing,--json
  -DEXPECTED_EXIT=64
  -DEXPECTED_REGEX=avant.error/v1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_hardware_unknown_subcommand COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,unknown
  -DEXPECTED_EXIT=64
  "-DEXPECTED_REGEX=unknown hardware subcommand"
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_plan_operation_rejected COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=plan,--cpu-cores,1,--ram-mb,64,--operation,unknown-op,--json
  -DEXPECTED_EXIT=2
  "-DEXPECTED_REGEX=not registered"
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_hardware_custom_profile COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,build,--profile-file,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/profile-v1.json,--json
  -DEXPECTED_REGEX=custom-inference
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_hardware_custom_profile_stdin COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,build,--profile-file,-,--json
  -DSTDIN_FILE=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/profile-v1.json
  -DEXPECTED_REGEX=avant.build/v1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_hardware_profile_conflict COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,build,--profile,general,--profile-file,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/profile-v1.json
  -DEXPECTED_EXIT=64
  -DEXPECTED_REGEX=cannot be combined
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_hardware_spec_json COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,--spec,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/hardware-v1.json,--json
  -DEXPECTED_REGEX=cpu-slice-small
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_hardware_spec_overcommit COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,--spec,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/hardware-overcommit.json,--json
  -DEXPECTED_EXIT=2
  -DEXPECTED_REGEX=avant.error/v1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_architecture_construct_json COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,construct,--spec,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/architecture-cpu-v1.json,--json
  -DEXPECTED_REGEX=avant.compiled/v1
  -DEXPECTED_NO_ANSI=1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_architecture_execute_json COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,execute,--spec,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/architecture-cpu-v1.json,--matrix-size,32,--json
  -DEXPECTED_REGEX=mpu:matrix:0
  -DEXPECTED_NO_ANSI=1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_architecture_software_gpu_execute_json COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,execute,--spec,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/architecture-software-gpu-v1.json,--matrix-size,32,--json
  -DEXPECTED_REGEX=software_emulation
  -DEXPECTED_NO_ANSI=1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_architecture_invalid_unit_rejected COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,construct,--spec,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/architecture-invalid-unit-v1.json,--json
  -DEXPECTED_EXIT=2
  -DEXPECTED_REGEX=not executable
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_architecture_physical_gpu_rejected COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,construct,--spec,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/architecture-physical-gpu-v1.json,--json
  -DEXPECTED_EXIT=2
  "-DEXPECTED_REGEX=Physical GPU construction is not implemented"
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_architecture_cuda_rejected COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,construct,--spec,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/architecture-unsupported-backend-v1.json,--json
  -DEXPECTED_EXIT=2
  -DEXPECTED_REGEX=unavailable
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_architecture_overcommit_rejected COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,construct,--spec,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/architecture-overcommit-v1.json,--json
  -DEXPECTED_EXIT=2
  "-DEXPECTED_REGEX=exceeding measured"
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_architecture_missing_spec COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,construct
  -DEXPECTED_EXIT=64
  -DEXPECTED_REGEX=requires --spec
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_architecture_stdin_execute COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,execute,--spec,-,--matrix-size,32,--json
  -DSTDIN_FILE=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/architecture-cpu-v1.json
  -DEXPECTED_REGEX=avant.execution/v1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)

add_test(NAME avant_hardware_execute_f64_json COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,execute,--spec,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/heterogeneous-architecture.json,--operation,matmul,--dtype,f64,--matrix-size,4,--threads,1,--json
  -DEXPECTED_REGEX=cpu-kernel
  -DEXPECTED_NO_ANSI=1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_hardware_execute_oversized_matrix COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,execute,--spec,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/heterogeneous-architecture.json,--matrix-size,2049
  -DEXPECTED_EXIT=64
  "-DEXPECTED_REGEX=must be between 2 and 2048"
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_hardware_operations_json COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,operations,--json
  -DEXPECTED_REGEX=avant.operations/v1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_hardware_components_json COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,components,--json
  -DEXPECTED_REGEX=avant.components/v1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_architecture_workload_execute_json COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,execute,--spec,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/heterogeneous-architecture.json,--workload,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/workload-attention.json,--memory-space,tensor:0,--threads,2,--json
  -DEXPECTED_REGEX=avant.workload-execution/v1
  -DEXPECTED_NO_ANSI=1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_architecture_workload_placement_json COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,execute,--spec,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/architecture-placement.json,--workload,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/workload-placement.json,--memory-space,host:matrix,--threads,1,--json
  -DEXPECTED_REGEX=input_transfer_bytes
  -DEXPECTED_NO_ANSI=1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_evolve_attention_json COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=evolve,--workload,attention,--operation,attention,--dtype,f64,--matrix-size,8,--threads,2,--json
  -DEXPECTED_REGEX=recommended_candidate
  -DEXPECTED_NO_ANSI=1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_evolve_json COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=evolve,--workload,inference,--matrix-size,32,--json
  -DEXPECTED_REGEX=avant.evolution/v1
  -DEXPECTED_NO_ANSI=1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_evolve_unsupported COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=evolve,--workload,attention,--operation,unknown-op,--matrix-size,32,--json
  -DEXPECTED_EXIT=2
  "-DEXPECTED_REGEX=not registered"
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_evolve_usage COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=evolve,--matrix-size,1
  -DEXPECTED_EXIT=64
  "-DEXPECTED_REGEX=must be between 2"
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_evolve_help COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=help,evolve
  -DEXPECTED_REGEX=experimental
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)

add_test(NAME avant_hardware_transfer_json COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,transfer,--spec,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/architecture-memory-transfer.json,--from,host:0,--to,host:1,--bytes,4096,--json
  -DEXPECTED_REGEX=avant.transfer/v1
  -DEXPECTED_NO_ANSI=1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_hardware_transfer_verified COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,transfer,--spec,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/architecture-memory-transfer.json,--from,host:0,--to,host:1,--json
  "-DEXPECTED_REGEX=\"verified\": true"
  -DEXPECTED_NO_ANSI=1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_hardware_transfer_link_metadata COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,transfer,--spec,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/architecture-memory-transfer.json,--from,host:0,--to,host:1,--json
  -DEXPECTED_REGEX=link:memory
  -DEXPECTED_NO_ANSI=1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_hardware_transfer_missing_link COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,transfer,--spec,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/heterogeneous-architecture.json,--from,host:0,--to,tensor:0,--json
  -DEXPECTED_EXIT=64
  "-DEXPECTED_REGEX=no supported interconnect"
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)

add_test(NAME avant_evolve_search_json COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  "-DARGS=evolve|--matrix-size|16|--threads|2|--max-candidates|5|--thread-options|1,2|--unit-options|1,2|--queue-depths|1,4|--json"
  "-DARGS_DELIMITER=|"
  -DEXPECTED_REGEX=mutations
  -DEXPECTED_NO_ANSI=1
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_evolve_search_flags_json COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=evolve,--matrix-size,16,--no-software-gpu,--no-parallel,--json
  "-DEXPECTED_REGEX=include_software_gpu.*false"
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_evolve_no_software_gpu COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=evolve,--matrix-size,16,--no-software-gpu,--no-parallel,--json
  "-DEXPECTED_REGEX=include_software_gpu.*false"
  "-DEXPECTED_ABSENT=\"kind\": \"software_gpu\""
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_evolve_bad_thread_options COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=evolve,--thread-options,0,2
  -DEXPECTED_EXIT=64
  "-DEXPECTED_REGEX=comma-separated list"
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
add_test(NAME avant_hardware_transfer_usage COMMAND ${CMAKE_COMMAND}
  -DCLI=$<TARGET_FILE:avant>
  -DARGS=hardware,transfer,--spec,${CMAKE_CURRENT_SOURCE_DIR}/fixtures/architecture-memory-transfer.json
  -DEXPECTED_EXIT=64
  "-DEXPECTED_REGEX=requires --spec FILE"
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli.cmake
)
