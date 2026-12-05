if(NOT DEFINED CLI)
  message(FATAL_ERROR "CLI is required")
endif()
if(NOT DEFINED EXPECTED_EXIT)
  set(EXPECTED_EXIT 0)
endif()
string(REPLACE "," ";" CLI_ARGS "${ARGS}")
execute_process(
  COMMAND "${CLI}" ${CLI_ARGS}
  RESULT_VARIABLE result
  OUTPUT_VARIABLE stdout
  ERROR_VARIABLE stderr
)
if(NOT result EQUAL EXPECTED_EXIT)
  message(FATAL_ERROR "expected exit ${EXPECTED_EXIT}, got ${result}\nstdout:\n${stdout}\nstderr:\n${stderr}")
endif()
if(DEFINED EXPECTED_REGEX)
  string(CONCAT combined "${stdout}" "${stderr}")
  if(NOT combined MATCHES "${EXPECTED_REGEX}")
    message(FATAL_ERROR "output did not match '${EXPECTED_REGEX}'\nstdout:\n${stdout}\nstderr:\n${stderr}")
  endif()
endif()
if(DEFINED EXPECTED_ABSENT)
  string(CONCAT combined "${stdout}" "${stderr}")
  if(combined MATCHES "${EXPECTED_ABSENT}")
    message(FATAL_ERROR "output unexpectedly matched '${EXPECTED_ABSENT}'\nstdout:\n${stdout}\nstderr:\n${stderr}")
  endif()
endif()
