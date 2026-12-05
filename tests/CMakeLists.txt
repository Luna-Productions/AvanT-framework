add_executable(avant_tests test_main.cpp)
target_link_libraries(avant_tests PRIVATE avant_scheduler)

add_test(NAME avant_tests COMMAND avant_tests)
add_test(NAME avant_doctor_json COMMAND avant doctor --json)
set_tests_properties(avant_doctor_json PROPERTIES
  PASS_REGULAR_EXPRESSION "avant.capabilities/v1"
)
