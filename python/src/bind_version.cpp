// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include <string>

#include "avant/version.hpp"
#include "bindings.hpp"
#include "helpers.hpp"

namespace avant::python {

void bind_version(py::module_& module) {
  module.attr("__version__") = std::string(kVersion);

  module.def("version", [] { return std::string(kVersion); },
             "Return the AvanT native version string.");

  module.def(
      "version_info",
      [] {
        py::dict info;
        info["major"] = kVersionMajor;
        info["minor"] = kVersionMinor;
        info["patch"] = kVersionPatch;
        info["version"] = std::string(kVersion);
        return info;
      },
      "Return the native version as a dictionary.");

  module.def(
      "schemas",
      [] {
        py::dict schemas;
        schemas["capabilities"] = std::string(kCapabilitiesSchema);
        schemas["plan"] = std::string(kPlanSchema);
        schemas["execution"] = std::string(kExecutionSchema);
        schemas["fabric"] = std::string(kFabricSchema);
        schemas["request"] = std::string(kRequestSchema);
        schemas["hardware"] = std::string(kHardwareDefinitionSchema);
        schemas["device"] = std::string(kDeviceSchema);
        schemas["profile"] = std::string(kProfileSchema);
        schemas["build"] = std::string(kBuildSchema);
        schemas["architecture"] = std::string(kArchitectureSchema);
        schemas["compiled"] = std::string(kCompiledSchema);
        schemas["evolution"] = std::string(kEvolutionSchema);
        schemas["workload"] = std::string(kWorkloadSchema);
        schemas["workload_execution"] =
            std::string(kWorkloadExecutionSchema);
        return schemas;
      },
      "Return the versioned JSON contract identifiers.");
}

}  // namespace avant::python
