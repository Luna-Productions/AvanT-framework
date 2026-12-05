#include <iostream>

#include "avant/hardware/cpu.hpp"

int main() {
  auto cpu = avant::discover_cpu();
  if (!cpu.ok()) {
    std::cerr << cpu.status().to_string() << "\n";
    return 1;
  }
  std::cout << cpu.value().effective_cores << " effective cores\n";
  return 0;
}
