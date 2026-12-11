// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/capi/avant.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <limits>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "avant/ahr/machine.hpp"
#include "avant/device/device.hpp"
#include "avant/hardware/capabilities.hpp"
#include "avant/runtime/execution.hpp"
#include "avant/version.hpp"

namespace {

// Handles are heap tokens, not pointers to engine state. Caller-provided
// pointers are only used as registry keys and are never dereferenced.
std::mutex handle_mutex;
std::unordered_set<avant_engine*> live_engines;

struct MachineRecord {
  avant::ahr::MachineBuildResult result;
  std::string report;
};

std::unordered_map<avant_machine*, std::unique_ptr<MachineRecord>>
    live_machines;

avant_status map_status(avant::StatusCode code) {
  switch (code) {
    case avant::StatusCode::ok:
      return AVANT_STATUS_OK;
    case avant::StatusCode::invalid_argument:
      return AVANT_STATUS_INVALID_ARGUMENT;
    case avant::StatusCode::unsupported:
      return AVANT_STATUS_UNSUPPORTED;
    case avant::StatusCode::not_found:
      return AVANT_STATUS_NOT_FOUND;
    case avant::StatusCode::resource_exhausted:
      return AVANT_STATUS_RESOURCE_EXHAUSTED;
    case avant::StatusCode::unavailable:
      return AVANT_STATUS_UNAVAILABLE;
    case avant::StatusCode::internal:
    default:
      return AVANT_STATUS_INTERNAL;
  }
}

bool error_struct_usable(const avant_error* error) {
  return error != nullptr &&
         error->struct_size >= sizeof(avant_error) &&
         error->abi_version == AVANT_CAPI_ABI_VERSION;
}

void set_error(avant_error* error, avant_status status,
               std::string_view message) {
  if (!error_struct_usable(error)) {
    return;
  }
  error->status = status;
  std::memset(error->message, 0, sizeof(error->message));
  const std::size_t length =
      message.size() < sizeof(error->message) - 1
          ? message.size()
          : sizeof(error->message) - 1;
  std::memcpy(error->message, message.data(), length);
}

void clear_error(avant_error* error) {
  if (!error_struct_usable(error)) {
    return;
  }
  error->status = AVANT_STATUS_OK;
  error->message[0] = '\0';
}

avant_status fail(avant_error* error, avant_status status,
                  std::string_view message) {
  set_error(error, status, message);
  return status;
}

avant_status fail_status(avant_error* error, const avant::Status& status) {
  return fail(error, map_status(status.code()), status.message());
}

avant_status copy_string(const std::string& value, char** out,
                         avant_error* error) {
  if (out == nullptr) {
    return fail(error, AVANT_STATUS_INVALID_ARGUMENT,
                "output string pointer must not be NULL");
  }
  *out = nullptr;
  if (value.size() == std::numeric_limits<std::size_t>::max()) {
    return fail(error, AVANT_STATUS_RESOURCE_EXHAUSTED,
                "output string is too large to copy");
  }
  char* buffer = static_cast<char*>(std::malloc(value.size() + 1));
  if (buffer == nullptr) {
    return fail(error, AVANT_STATUS_RESOURCE_EXHAUSTED,
                "could not allocate an output string");
  }
  std::memcpy(buffer, value.c_str(), value.size() + 1);
  *out = buffer;
  return AVANT_STATUS_OK;
}

template <typename Function>
avant_status guarded(avant_error* error, Function&& function) {
  try {
    clear_error(error);
    return function();
  } catch (const std::bad_alloc&) {
    return fail(error, AVANT_STATUS_RESOURCE_EXHAUSTED,
                "out of memory while servicing the C ABI call");
  } catch (const std::exception& exception) {
    return fail(error, AVANT_STATUS_INTERNAL, exception.what());
  } catch (...) {
    return fail(error, AVANT_STATUS_INTERNAL,
                "unknown C++ exception crossed the C ABI boundary");
  }
}

}  // namespace

struct avant_engine {
  std::uint64_t reserved = 0;
};

struct avant_machine {
  std::uint64_t reserved = 0;
};

namespace {

bool engine_is_live(avant_engine* engine) {
  if (engine == nullptr) {
    return false;
  }
  std::lock_guard lock(handle_mutex);
  return live_engines.find(engine) != live_engines.end();
}

MachineRecord* machine_record(avant_machine* machine) {
  if (machine == nullptr) {
    return nullptr;
  }
  std::lock_guard lock(handle_mutex);
  const auto iterator = live_machines.find(machine);
  return iterator == live_machines.end() ? nullptr : iterator->second.get();
}

}  // namespace

extern "C" {

uint32_t avant_capi_abi_version(void) { return AVANT_CAPI_ABI_VERSION; }

const char* avant_capi_version_string(void) { return avant::kVersion.data(); }

const char* avant_status_name(avant_status status) {
  switch (status) {
    case AVANT_STATUS_OK:
      return "ok";
    case AVANT_STATUS_INVALID_ARGUMENT:
      return "invalid_argument";
    case AVANT_STATUS_UNSUPPORTED:
      return "unsupported";
    case AVANT_STATUS_NOT_FOUND:
      return "not_found";
    case AVANT_STATUS_RESOURCE_EXHAUSTED:
      return "resource_exhausted";
    case AVANT_STATUS_UNAVAILABLE:
      return "unavailable";
    case AVANT_STATUS_INTERNAL:
      return "internal";
    case AVANT_STATUS_VERSION_MISMATCH:
      return "version_mismatch";
    default:
      return "unknown";
  }
}

avant_status avant_version_json(char** out_json, avant_error* error) {
  return guarded(error, [&]() {
    if (out_json == nullptr) {
      return fail(error, AVANT_STATUS_INVALID_ARGUMENT,
                  "output string pointer must not be NULL");
    }
    *out_json = nullptr;
    const std::string document =
        std::string(R"({"schema":")") + std::string(avant::kVersionSchema) +
        R"(","version":")" + std::string(avant::kVersion) + R"("})";
    return copy_string(document, out_json, error);
  });
}

avant_status avant_engine_create(avant_engine** out_engine,
                                 avant_error* error) {
  return guarded(error, [&]() -> avant_status {
    if (out_engine == nullptr) {
      return fail(error, AVANT_STATUS_INVALID_ARGUMENT,
                  "out_engine must not be NULL");
    }
    *out_engine = nullptr;
    auto engine = std::make_unique<avant_engine>();
    {
      std::lock_guard lock(handle_mutex);
      live_engines.insert(engine.get());
    }
    *out_engine = engine.release();
    return AVANT_STATUS_OK;
  });
}

void avant_engine_destroy(avant_engine* engine) {
  if (engine == nullptr) {
    return;
  }
  std::unique_ptr<avant_engine> owned;
  {
    std::lock_guard lock(handle_mutex);
    const auto iterator = live_engines.find(engine);
    if (iterator == live_engines.end()) {
      return;
    }
    live_engines.erase(iterator);
    owned.reset(engine);
  }
}

avant_status avant_engine_capabilities(avant_engine* engine,
                                       avant_capabilities* out_capabilities,
                                       avant_error* error) {
  return guarded(error, [&]() -> avant_status {
    if (!engine_is_live(engine)) {
      return fail(error, AVANT_STATUS_INVALID_ARGUMENT,
                  "engine handle is NULL or invalid");
    }
    if (out_capabilities == nullptr) {
      return fail(error, AVANT_STATUS_INVALID_ARGUMENT,
                  "out_capabilities must not be NULL");
    }
    const uint32_t struct_size = out_capabilities->struct_size;
    const uint32_t abi_version = out_capabilities->abi_version;
    if (struct_size < 2 * sizeof(uint32_t)) {
      return fail(error, AVANT_STATUS_INVALID_ARGUMENT,
                  "avant_capabilities.struct_size is too small");
    }
    if (abi_version != AVANT_CAPI_ABI_VERSION) {
      return fail(error, AVANT_STATUS_VERSION_MISMATCH,
                  "avant_capabilities.abi_version does not match the "
                  "library ABI version");
    }
    std::memset(out_capabilities, 0,
                std::min<std::size_t>(struct_size,
                                      sizeof(avant_capabilities)));
    out_capabilities->struct_size = struct_size;
    out_capabilities->abi_version = abi_version;

    auto report = avant::discover_capabilities();
    if (!report.ok()) {
      return fail_status(error, report.status());
    }
    const avant::CapabilityReport& capabilities = report.value();
    unsigned available_backends = 0;
    for (const auto& backend : capabilities.backends) {
      if (backend.available) {
        ++available_backends;
      }
    }

#define AVANT_SET_CAP(field, value)                                       \
  do {                                                                    \
    if (offsetof(avant_capabilities, field) + sizeof(out_capabilities->field) <= \
        struct_size) {                                                    \
      out_capabilities->field = (value);                                  \
    }                                                                     \
  } while (0)

    AVANT_SET_CAP(logical_cores, capabilities.cpu.logical_cores);
    AVANT_SET_CAP(affinity_cores, capabilities.cpu.affinity_cores);
    AVANT_SET_CAP(effective_cores, capabilities.cpu.effective_cores);
    AVANT_SET_CAP(memory_total_bytes,
                  capabilities.cpu.host_memory.effective_total_bytes);
    AVANT_SET_CAP(memory_available_bytes,
                  capabilities.cpu.host_memory.effective_available_bytes);
    AVANT_SET_CAP(backend_count, available_backends);
    uint32_t flags = 0;
    if (capabilities.cpu.logical_cores > 0) {
      flags |= AVANT_CAPABILITY_CPU;
      flags |= AVANT_CAPABILITY_SOFTWARE_GPU;
    }
    if (!capabilities.gpus.physical_gpus.empty()) {
      flags |= AVANT_CAPABILITY_PHYSICAL_GPU;
    }
    AVANT_SET_CAP(flags, flags);
    const auto gpu_count = capabilities.gpus.physical_gpus.size();
    AVANT_SET_CAP(physical_gpu_count,
                  gpu_count > UINT32_MAX
                      ? UINT32_MAX
                      : static_cast<std::uint32_t>(gpu_count));
#undef AVANT_SET_CAP
    return AVANT_STATUS_OK;
  });
}

avant_status avant_engine_capabilities_json(avant_engine* engine,
                                            char** out_json,
                                            avant_error* error) {
  return guarded(error, [&]() -> avant_status {
    if (out_json == nullptr) {
      return fail(error, AVANT_STATUS_INVALID_ARGUMENT,
                  "output string pointer must not be NULL");
    }
    *out_json = nullptr;
    if (!engine_is_live(engine)) {
      return fail(error, AVANT_STATUS_INVALID_ARGUMENT,
                  "engine handle is NULL or invalid");
    }
    auto report = avant::discover_capabilities();
    if (!report.ok()) {
      return fail_status(error, report.status());
    }
    return copy_string(avant::to_json(report.value()), out_json, error);
  });
}

avant_status avant_engine_devices_json(avant_engine* engine, char** out_json,
                                       avant_error* error) {
  return guarded(error, [&]() -> avant_status {
    if (out_json == nullptr) {
      return fail(error, AVANT_STATUS_INVALID_ARGUMENT,
                  "output string pointer must not be NULL");
    }
    *out_json = nullptr;
    if (!engine_is_live(engine)) {
      return fail(error, AVANT_STATUS_INVALID_ARGUMENT,
                  "engine handle is NULL or invalid");
    }
    auto report = avant::discover_devices();
    if (!report.ok()) {
      return fail_status(error, report.status());
    }
    return copy_string(avant::to_json(report.value()), out_json, error);
  });
}

avant_status avant_engine_validate_ahr_json(avant_engine* engine,
                                            const char* document,
                                            size_t length, char** out_json,
                                            avant_error* error) {
  return guarded(error, [&]() -> avant_status {
    if (out_json == nullptr) {
      return fail(error, AVANT_STATUS_INVALID_ARGUMENT,
                  "output string pointer must not be NULL");
    }
    *out_json = nullptr;
    if (!engine_is_live(engine)) {
      return fail(error, AVANT_STATUS_INVALID_ARGUMENT,
                  "engine handle is NULL or invalid");
    }
    if (document == nullptr || length == 0) {
      return fail(error, AVANT_STATUS_INVALID_ARGUMENT,
                  "AHNR document must not be empty");
    }
    auto spec =
        avant::ahr::parse_machine_spec(std::string_view(document, length));
    if (!spec.ok()) {
      return fail_status(error, spec.status());
    }
    auto validation = avant::ahr::validate_machine_spec(spec.value());
    if (!validation.ok()) {
      return fail_status(error, validation.status());
    }
    return copy_string(avant::ahr::to_json(validation.value()), out_json,
                       error);
  });
}

avant_status avant_engine_build_ahr_json(avant_engine* engine,
                                         const char* document, size_t length,
                                         avant_machine** out_machine,
                                         char** out_json, avant_error* error) {
  return guarded(error, [&]() -> avant_status {
    if (out_machine != nullptr) {
      *out_machine = nullptr;
    }
    if (out_json != nullptr) {
      *out_json = nullptr;
    }
    if (!engine_is_live(engine)) {
      return fail(error, AVANT_STATUS_INVALID_ARGUMENT,
                  "engine handle is NULL or invalid");
    }
    if (out_machine == nullptr) {
      return fail(error, AVANT_STATUS_INVALID_ARGUMENT,
                  "out_machine must not be NULL");
    }
    if (document == nullptr || length == 0) {
      return fail(error, AVANT_STATUS_INVALID_ARGUMENT,
                  "AHNR document must not be empty");
    }
    auto spec =
        avant::ahr::parse_machine_spec(std::string_view(document, length));
    if (!spec.ok()) {
      return fail_status(error, spec.status());
    }
    auto build = avant::ahr::build_machine(spec.value());
    if (!build.ok()) {
      return fail_status(error, build.status());
    }
    const std::string report = avant::ahr::to_json(build.value());
    if (out_json != nullptr) {
      const avant_status status = copy_string(report, out_json, error);
      if (status != AVANT_STATUS_OK) {
        return status;
      }
    }
    if (!build.value().accepted) {
      avant_status status = AVANT_STATUS_INVALID_ARGUMENT;
      for (const auto& issue : build.value().validation.errors) {
        if (issue.code.find("unsupported") != std::string::npos ||
            issue.code.rfind("gpu.", 0) == 0 ||
            issue.code.rfind("backend.", 0) == 0 ||
            issue.code.rfind("storage.", 0) == 0) {
          status = AVANT_STATUS_UNSUPPORTED;
          break;
        }
      }
      const std::string message =
          build.value().validation.errors.empty()
              ? "AHNR machine was rejected"
              : build.value().validation.errors.front().message;
      set_error(error, status, message);
      return status;
    }
    auto machine = std::make_unique<MachineRecord>();
    machine->result = std::move(build.value());
    machine->report = report;
    auto handle = std::make_unique<avant_machine>();
    {
      std::lock_guard lock(handle_mutex);
      live_machines.emplace(handle.get(), std::move(machine));
    }
    *out_machine = handle.release();
    return AVANT_STATUS_OK;
  });
}

avant_status avant_machine_report_json(avant_machine* machine, char** out_json,
                                       avant_error* error) {
  return guarded(error, [&]() -> avant_status {
    if (out_json == nullptr) {
      return fail(error, AVANT_STATUS_INVALID_ARGUMENT,
                  "output string pointer must not be NULL");
    }
    *out_json = nullptr;
    MachineRecord* record = machine_record(machine);
    if (record == nullptr) {
      return fail(error, AVANT_STATUS_INVALID_ARGUMENT,
                  "machine handle is NULL or invalid");
    }
    return copy_string(record->report, out_json, error);
  });
}

avant_status avant_machine_capacity_json(avant_machine* machine,
                                         char** out_json,
                                         avant_error* error) {
  return guarded(error, [&]() -> avant_status {
    if (out_json == nullptr) {
      return fail(error, AVANT_STATUS_INVALID_ARGUMENT,
                  "output string pointer must not be NULL");
    }
    *out_json = nullptr;
    MachineRecord* record = machine_record(machine);
    if (record == nullptr) {
      return fail(error, AVANT_STATUS_INVALID_ARGUMENT,
                  "machine handle is NULL or invalid");
    }
    return copy_string(
        avant::ahr::to_json(record->result.validation.capacity), out_json,
        error);
  });
}

avant_status avant_machine_execute(avant_machine* machine,
                                   const char* operation, const char* dtype,
                                   uint32_t matrix_size, uint32_t threads,
                                   uint64_t timeout_ms, char** out_json,
                                   avant_error* error) {
  return guarded(error, [&]() -> avant_status {
    if (out_json == nullptr) {
      return fail(error, AVANT_STATUS_INVALID_ARGUMENT,
                  "output string pointer must not be NULL");
    }
    *out_json = nullptr;
    MachineRecord* record = machine_record(machine);
    if (record == nullptr) {
      return fail(error, AVANT_STATUS_INVALID_ARGUMENT,
                  "machine handle is NULL or invalid");
    }
    avant::DeviceExecutionRequest request;
    if (operation != nullptr) {
      request.operation = operation;
    }
    if (dtype != nullptr) {
      request.dtype = dtype;
    }
    request.matrix_size = matrix_size;
    request.threads = threads;
    request.timeout_ms = timeout_ms;
    auto report = avant::ahr::execute_machine(record->result, request);
    if (!report.ok()) {
      return fail_status(error, report.status());
    }
    return copy_string(avant::to_json(report.value()), out_json, error);
  });
}

avant_status avant_machine_execute_json(avant_machine* machine,
                                        const char* document, size_t length,
                                        char** out_json, avant_error* error) {
  return guarded(error, [&]() -> avant_status {
    if (out_json == nullptr) {
      return fail(error, AVANT_STATUS_INVALID_ARGUMENT,
                  "output string pointer must not be NULL");
    }
    *out_json = nullptr;
    MachineRecord* record = machine_record(machine);
    if (record == nullptr) {
      return fail(error, AVANT_STATUS_INVALID_ARGUMENT,
                  "machine handle is NULL or invalid");
    }
    if (document == nullptr || length == 0) {
      return fail(error, AVANT_STATUS_INVALID_ARGUMENT,
                  "execution request must not be empty");
    }
    auto request = avant::ahr::parse_execution_request(
        std::string_view(document, length));
    if (!request.ok()) {
      return fail_status(error, request.status());
    }
    auto report = avant::ahr::execute_machine(record->result, request.value());
    if (!report.ok()) {
      return fail_status(error, report.status());
    }
    return copy_string(avant::to_json(report.value()), out_json, error);
  });
}

void avant_machine_destroy(avant_machine* machine) {
  if (machine == nullptr) {
    return;
  }
  std::unique_ptr<MachineRecord> record;
  std::unique_ptr<avant_machine> owned;
  {
    std::lock_guard lock(handle_mutex);
    const auto iterator = live_machines.find(machine);
    if (iterator == live_machines.end()) {
      return;
    }
    record = std::move(iterator->second);
    live_machines.erase(iterator);
    owned.reset(machine);
  }
}

void avant_string_free(char* string) { std::free(string); }

}  // extern "C"
