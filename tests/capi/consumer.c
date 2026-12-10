/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 Neko AI */

#include <stdio.h>
#include <string.h>

#include "avant/capi/avant.h"

#define CHECK(condition, message)              \
  do {                                         \
    if (!(condition)) {                        \
      fprintf(stderr, "FAIL: %s\n", message);  \
      return 1;                                \
    }                                          \
  } while (0)

static const char* kMachine =
    "{"
    "\"schema\":\"avant.ahr/v1\","
    "\"id\":\"ahr:c-consumer\","
    "\"cpu\":{\"units\":[{\"id\":\"cpu:0\",\"kind\":\"matrix\","
    "\"vcpus\":2,\"threads\":1,\"operations\":[\"matmul\"],"
    "\"dtypes\":[\"uint64\"]}]},"
    "\"memory\":{\"spaces\":[{\"id\":\"ram:0\",\"domain\":\"host_ram\","
    "\"bytes\":8388608}]}"
    "}";

int main(void) {
  CHECK(avant_capi_abi_version() == AVANT_CAPI_ABI_VERSION,
        "C ABI version matches the header");

  avant_error error;
  memset(&error, 0, sizeof(error));
  error.struct_size = sizeof(error);
  error.abi_version = AVANT_CAPI_ABI_VERSION;

  char* version_json = NULL;
  CHECK(avant_version_json(&version_json, &error) == AVANT_STATUS_OK &&
            version_json != NULL,
        "version JSON");
  CHECK(strstr(version_json, "avant.version/v1") != NULL,
        "version JSON schema");
  avant_string_free(version_json);

  memset(&error, 0, sizeof(error));
  error.struct_size = sizeof(error);
  error.abi_version = AVANT_CAPI_ABI_VERSION;

  avant_engine* engine = NULL;
  CHECK(avant_engine_create(&engine, &error) == AVANT_STATUS_OK &&
            engine != NULL,
        "engine creation");

  avant_capabilities capabilities;
  memset(&capabilities, 0, sizeof(capabilities));
  capabilities.struct_size = sizeof(capabilities);
  capabilities.abi_version = AVANT_CAPI_ABI_VERSION;
  CHECK(avant_engine_capabilities(engine, &capabilities, &error) ==
            AVANT_STATUS_OK,
        "structured capabilities");
  CHECK(capabilities.logical_cores > 0, "measured logical cores");
  CHECK((capabilities.flags & AVANT_CAPABILITY_CPU) != 0,
        "CPU capability flag");

  char* json = NULL;
  CHECK(avant_engine_validate_ahr_json(engine, kMachine, strlen(kMachine),
                                       &json, &error) == AVANT_STATUS_OK &&
            json != NULL,
        "AHNR validation");
  CHECK(strstr(json, "avant.ahr-validation/v1") != NULL,
        "validation report schema");
  avant_string_free(json);
  json = NULL;

  avant_machine* machine = NULL;
  CHECK(avant_engine_build_ahr_json(engine, kMachine, strlen(kMachine),
                                    &machine, &json, &error) ==
                AVANT_STATUS_OK &&
            machine != NULL,
        "AHNR machine build");
  avant_string_free(json);
  json = NULL;

  char* execution = NULL;
  CHECK(avant_machine_execute(machine, "matmul", "uint64", 8, 1, 0,
                              &execution, &error) == AVANT_STATUS_OK &&
            execution != NULL,
        "AHNR machine execution");
  CHECK(strstr(execution, "avant.execution/v1") != NULL,
        "execution report schema");
  CHECK(strstr(execution, "\"succeeded\": true") != NULL,
        "execution succeeded");
  avant_string_free(execution);

  avant_machine_destroy(machine);
  avant_engine_destroy(engine);

  printf("avant C ABI consumer ok\n");
  return 0;
}
