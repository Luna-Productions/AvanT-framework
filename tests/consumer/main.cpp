#include <iostream>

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
  std::cout << report.devices.size() << " devices, " << executable
            << " executable\n";
  return executable == 0 ? 1 : 0;
}
