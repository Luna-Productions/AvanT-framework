add_executable(avant_tests test_main.cpp)
target_link_libraries(avant_tests PRIVATE avant_evolution avant_ahr)
if(AVANT_BUILD_CAPI)
  target_link_libraries(avant_tests PRIVATE avant_capi)
  target_compile_definitions(avant_tests PRIVATE AVANT_HAS_CAPI=1)
endif()
target_include_directories(avant_tests PRIVATE ${PROJECT_SOURCE_DIR}/include)
target_compile_definitions(avant_tests PRIVATE
  AVANT_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
)

add_test(NAME avant_tests COMMAND avant_tests)

if(AVANT_BUILD_CAPI)
  enable_language(C)
  add_executable(avant_capi_consumer capi/consumer.c)
  target_link_libraries(avant_capi_consumer PRIVATE avant_capi)
  add_test(NAME avant_capi_consumer COMMAND avant_capi_consumer)
  if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.22)
    set_tests_properties(avant_tests avant_capi_consumer PROPERTIES
      ENVIRONMENT_MODIFICATION
        "PATH=path_list_prepend:$<TARGET_FILE_DIR:avant_capi>"
    )
  endif()

  find_program(AVANT_CARGO_EXECUTABLE cargo)
  # The Rust fixture does not link the sanitizer runtime, so a sanitizer build
  # cannot load the instrumented shared library through it.
  if(CMAKE_CXX_FLAGS MATCHES "-fsanitize" OR
     CMAKE_C_FLAGS MATCHES "-fsanitize" OR
     CMAKE_EXE_LINKER_FLAGS MATCHES "-fsanitize")
    set(AVANT_CARGO_EXECUTABLE "AVANT_CARGO_EXECUTABLE-NOTFOUND")
  endif()
  if(AVANT_CARGO_EXECUTABLE)
    add_test(NAME avant_capi_rust
      COMMAND ${CMAKE_COMMAND} -E env
        AVANT_CAPI_LIB_DIR=$<TARGET_FILE_DIR:avant_capi>
        LD_LIBRARY_PATH=$<TARGET_FILE_DIR:avant_capi>
        DYLD_LIBRARY_PATH=$<TARGET_FILE_DIR:avant_capi>
        CARGO_NET_OFFLINE=true
        ${AVANT_CARGO_EXECUTABLE} run --quiet
        --manifest-path ${CMAKE_CURRENT_SOURCE_DIR}/capi/rust/Cargo.toml
    )
    set_tests_properties(avant_capi_rust PROPERTIES
      WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/capi/rust
    )
    if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.22)
      set_tests_properties(avant_capi_rust PROPERTIES
        ENVIRONMENT_MODIFICATION
          "PATH=path_list_prepend:$<TARGET_FILE_DIR:avant_capi>"
      )
    endif()
  endif()
endif()
