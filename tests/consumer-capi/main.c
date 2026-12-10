/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 Neko AI */

#include <stdio.h>
#include <string.h>

#include "avant/capi/avant.h"

int main(void) {
  if (avant_capi_abi_version() != AVANT_CAPI_ABI_VERSION) {
    fprintf(stderr, "unexpected C ABI version\n");
    return 1;
  }
  avant_error error;
  memset(&error, 0, sizeof(error));
  error.struct_size = sizeof(error);
  error.abi_version = AVANT_CAPI_ABI_VERSION;

  avant_engine* engine = NULL;
  if (avant_engine_create(&engine, &error) != AVANT_STATUS_OK ||
      engine == NULL) {
    fprintf(stderr, "engine creation failed: %s\n", error.message);
    return 1;
  }

  const char* document =
      "{\"schema\":\"avant.ahr/v1\",\"id\":\"ahr:installed-consumer\","
      "\"cpu\":{\"units\":[{\"id\":\"cpu:0\",\"kind\":\"matrix\","
      "\"vcpus\":2,\"threads\":1}]},"
      "\"memory\":{\"spaces\":[{\"id\":\"ram:0\",\"domain\":\"host_ram\","
      "\"bytes\":4194304}]}}";
  avant_machine* machine = NULL;
  char* json = NULL;
  if (avant_engine_build_ahr_json(engine, document, strlen(document), &machine,
                                  &json, &error) != AVANT_STATUS_OK ||
      machine == NULL) {
    fprintf(stderr, "machine build failed: %s\n", error.message);
    return 1;
  }
  avant_string_free(json);

  char* execution = NULL;
  if (avant_machine_execute(machine, "matmul", "uint64", 8, 1, 0, &execution,
                            &error) != AVANT_STATUS_OK) {
    fprintf(stderr, "execution failed: %s\n", error.message);
    return 1;
  }
  if (strstr(execution, "\"succeeded\": true") == NULL) {
    fprintf(stderr, "execution did not succeed\n");
    return 1;
  }
  avant_string_free(execution);
  avant_machine_destroy(machine);
  avant_engine_destroy(engine);
  printf("installed AvanT C ABI consumer ok\n");
  return 0;
}
