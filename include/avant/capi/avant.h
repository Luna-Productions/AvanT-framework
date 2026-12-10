/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 Neko AI */

#ifndef AVANT_CAPI_H
#define AVANT_CAPI_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * AvanT C ABI for native integrations such as Angius.
 *
 * The ABI is versioned. A caller must compare avant_capi_abi_version() with
 * AVANT_CAPI_ABI_VERSION before using the library. Structures that may grow
 * begin with a struct_size and abi_version field. A caller sets struct_size to
 * sizeof(the struct) and abi_version to AVANT_CAPI_ABI_VERSION. The library
 * writes only the fields that fit in struct_size.
 *
 * Ownership:
 *   - avant_engine and avant_machine are opaque handles owned by the caller
 *     and released with their destroy function.
 *   - Every char* returned through an out parameter is owned by the caller and
 *     must be released with avant_string_free().
 *   - Returned const char* values such as avant_capi_version_string() point to
 *     static storage and must not be freed.
 *
 * Errors:
 *   - Functions return avant_status. AVANT_STATUS_OK means the call completed.
 *   - A non-OK status is described in the caller-provided avant_error.
 *   - C++ exceptions never cross this boundary.
 */

#define AVANT_CAPI_ABI_VERSION 1u

#if defined(_WIN32) && defined(AVANT_CAPI_SHARED)
#if defined(AVANT_CAPI_BUILD)
#define AVANT_CAPI_EXPORT __declspec(dllexport)
#else
#define AVANT_CAPI_EXPORT __declspec(dllimport)
#endif
#elif defined(__GNUC__) && defined(AVANT_CAPI_SHARED)
#define AVANT_CAPI_EXPORT __attribute__((visibility("default")))
#else
#define AVANT_CAPI_EXPORT
#endif

typedef enum avant_status {
  AVANT_STATUS_OK = 0,
  AVANT_STATUS_INVALID_ARGUMENT = 1,
  AVANT_STATUS_UNSUPPORTED = 2,
  AVANT_STATUS_NOT_FOUND = 3,
  AVANT_STATUS_RESOURCE_EXHAUSTED = 4,
  AVANT_STATUS_UNAVAILABLE = 5,
  AVANT_STATUS_INTERNAL = 6,
  AVANT_STATUS_VERSION_MISMATCH = 7
} avant_status;

#define AVANT_ERROR_MESSAGE_CAPACITY 512u

typedef struct avant_error {
  uint32_t struct_size;
  uint32_t abi_version;
  avant_status status;
  char message[AVANT_ERROR_MESSAGE_CAPACITY];
} avant_error;

typedef struct avant_engine avant_engine;
typedef struct avant_machine avant_machine;

/* Capability flags. */
#define AVANT_CAPABILITY_CPU 1u
#define AVANT_CAPABILITY_SOFTWARE_GPU 2u
#define AVANT_CAPABILITY_PHYSICAL_GPU 4u

typedef struct avant_capabilities {
  uint32_t struct_size;
  uint32_t abi_version;
  uint32_t logical_cores;
  uint32_t affinity_cores;
  double effective_cores;
  uint64_t memory_total_bytes;
  uint64_t memory_available_bytes;
  uint32_t backend_count;
  uint32_t flags;
  /* Physical display controllers discovered on the host. A nonzero count does
   * not imply a GPU execution backend or exposed VRAM. */
  uint32_t physical_gpu_count;
} avant_capabilities;

AVANT_CAPI_EXPORT uint32_t avant_capi_abi_version(void);
AVANT_CAPI_EXPORT const char* avant_capi_version_string(void);
AVANT_CAPI_EXPORT const char* avant_status_name(avant_status status);

/* Version as an avant.version/v1 JSON document. Caller frees with
 * avant_string_free(). */
AVANT_CAPI_EXPORT avant_status avant_version_json(char** out_json,
                                                 avant_error* error);

/* Engine lifecycle. */
AVANT_CAPI_EXPORT avant_status avant_engine_create(avant_engine** out_engine,
                                                   avant_error* error);
AVANT_CAPI_EXPORT void avant_engine_destroy(avant_engine* engine);

/* Structured capability probe with size/version negotiation. */
AVANT_CAPI_EXPORT avant_status avant_engine_capabilities(
    avant_engine* engine, avant_capabilities* out_capabilities,
    avant_error* error);

/* Measured host capabilities as avant.capabilities/v1 JSON. */
AVANT_CAPI_EXPORT avant_status avant_engine_capabilities_json(
    avant_engine* engine, char** out_json, avant_error* error);

/* Artificial-device and backend view as avant.device/v1 JSON. */
AVANT_CAPI_EXPORT avant_status avant_engine_devices_json(
    avant_engine* engine, char** out_json, avant_error* error);

/*
 * Validates an avant.ahr/v1 machine document. The call returns
 * AVANT_STATUS_OK when the document parsed, even when the validation report
 * says valid=false. Inspect the avant.ahr-validation/v1 JSON.
 */
AVANT_CAPI_EXPORT avant_status avant_engine_validate_ahr_json(
    avant_engine* engine, const char* document, size_t length, char** out_json,
    avant_error* error);

/*
 * Builds an AHNR machine. On success *out_machine is set and out_json contains
 * avant.ahr-build/v1. On rejection *out_machine is NULL, out_json still
 * contains the build report when out_json is non-NULL, and the status is
 * AVANT_STATUS_UNSUPPORTED or AVANT_STATUS_INVALID_ARGUMENT.
 */
AVANT_CAPI_EXPORT avant_status avant_engine_build_ahr_json(
    avant_engine* engine, const char* document, size_t length,
    avant_machine** out_machine, char** out_json, avant_error* error);

/* Machine reports. */
AVANT_CAPI_EXPORT avant_status avant_machine_report_json(
    avant_machine* machine, char** out_json, avant_error* error);
AVANT_CAPI_EXPORT avant_status avant_machine_capacity_json(
    avant_machine* machine, char** out_json, avant_error* error);

/*
 * Executes one operation. The call returns AVANT_STATUS_OK when an
 * avant.execution/v1 report was produced; inspect succeeded and state in the
 * report. Invalid requests return a non-OK status.
 */
AVANT_CAPI_EXPORT avant_status avant_machine_execute(
    avant_machine* machine, const char* operation, const char* dtype,
    uint32_t matrix_size, uint32_t threads, uint64_t timeout_ms,
    char** out_json, avant_error* error);

/* Executes an avant.ahr-execution-request/v1 JSON document. */
AVANT_CAPI_EXPORT avant_status avant_machine_execute_json(
    avant_machine* machine, const char* document, size_t length,
    char** out_json, avant_error* error);

AVANT_CAPI_EXPORT void avant_machine_destroy(avant_machine* machine);
AVANT_CAPI_EXPORT void avant_string_free(char* string);

#ifdef __cplusplus
}  /* extern "C" */
#endif

#endif /* AVANT_CAPI_H */
