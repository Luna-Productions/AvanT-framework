// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "avant/core/result.hpp"
#include "avant/device/device.hpp"
#include "avant/runtime/execution.hpp"

namespace avant {

// A backend kind names the execution family. Only `cpu` has a concrete
// implementation in this build. The remaining kinds are interface boundaries
// for future physical backends and are never reported as available.
enum class BackendKind {
  cpu,
  cuda,
  hip,
  vulkan,
  sycl,
  software,
  remote,
};

[[nodiscard]] const char* backend_kind_name(BackendKind kind) noexcept;

struct BackendExecutionRequest {
  std::string operation = "matmul";
  std::string dtype = "uint64";
  unsigned matrix_size = 64;
  unsigned threads = 1;
  std::uint64_t timeout_ms = 0;
  std::uint64_t ram_bytes = 0;
};

// Execution backends expose capability discovery separately from execution.
// A backend may be discoverable but unavailable; callers must check both.
class ExecutionBackend {
 public:
  virtual ~ExecutionBackend() = default;

  [[nodiscard]] virtual std::string_view id() const noexcept = 0;
  [[nodiscard]] virtual std::string_view execution_class() const noexcept = 0;
  [[nodiscard]] virtual bool available() const noexcept = 0;
  [[nodiscard]] virtual BackendDescriptor descriptor() const = 0;
  [[nodiscard]] virtual Result<ExecutionReport> execute(
      const BackendExecutionRequest& request) const = 0;
};

// Returns a descriptor for a known backend id, including unavailable future
// backends. Returns nullopt for an unknown id.
[[nodiscard]] std::optional<BackendDescriptor> find_backend(
    std::string_view id);

// Creates an execution backend. Unavailable or unknown backends return an
// explicit Status; there is no CPU fallback.
[[nodiscard]] Result<std::unique_ptr<ExecutionBackend>> create_backend(
    std::string_view id);

}  // namespace avant
