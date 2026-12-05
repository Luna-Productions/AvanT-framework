#include <iostream>
#include <string>

#include "avant/construction/construction.hpp"
#include "avant/device/device.hpp"

int main() {
  auto devices = avant::discover_devices();
  if (!devices.ok()) {
    std::cerr << devices.status().to_string() << "\n";
    return 1;
  }
  const auto& report = devices.value();
  std::size_t executable = 0;
  for (const auto& device : report.devices) {
    if (device.executable) {
      ++executable;
    }
  }

  const std::string architecture = R"({
    "schema": "avant.architecture/v1",
    "id": "consumer-cpu",
    "kind": "cpu",
    "processing_units": [
      {"id": "mpu:0", "kind": "matrix", "operations": ["matmul"],
       "dtypes": ["uint64"]}
    ],
    "memory_spaces": [
      {"id": "host:0", "domain": "host_ram", "bytes": 1048576}
    ],
    "interconnects": [
      {"id": "link:host", "from": "mpu:0", "to": "host:0"}
    ],
    "queues": [{"id": "queue:0"}]
  })";
  auto spec = avant::parse_architecture(architecture);
  if (!spec.ok()) {
    std::cerr << spec.status().to_string() << "\n";
    return 1;
  }
  auto compiled = avant::compile_architecture(spec.value());
  if (!compiled.ok() || !compiled.value().executable) {
    std::cerr << "architecture compilation failed\n";
    return 1;
  }
  avant::DeviceExecutionRequest request;
  request.matrix_size = 16;
  auto execution = avant::execute_device(compiled.value(), request);
  if (!execution.ok() || !execution.value().succeeded) {
    std::cerr << "architecture execution failed\n";
    return 1;
  }
  std::cout << report.devices.size() << " devices, " << executable
            << " executable; constructed and executed "
            << compiled.value().id << "\n";
  return executable == 0 ? 1 : 0;
}
