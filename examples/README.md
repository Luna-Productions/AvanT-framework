# Examples

AvanT is consumed as a library. The discontinued `avant` command-line product is
not part of the 0.4.0 repository, so these examples use the C++, C ABI and
Python APIs directly.

## 1. C++: discover, validate and build an AHNR machine

```cpp
#include <iostream>

#include "avant/ahr/machine.hpp"
#include "avant/hardware/capabilities.hpp"

int main() {
  auto capabilities = avant::discover_capabilities();
  if (!capabilities.ok()) {
    return 1;
  }
  std::cout << "logical cores: " << capabilities.value().cpu.logical_cores
            << "\n";

  const std::string document = R"({
    "schema": "avant.ahr/v1",
    "id": "ahr:example",
    "cpu": {"units": [{"id": "cpu:0", "kind": "matrix",
                       "vcpus": 4, "threads": 2}]},
    "memory": {"spaces": [{"id": "ram:0", "domain": "host_ram",
                           "bytes": 33554432}]}
  })";

  auto spec = avant::ahr::parse_machine_spec(document);
  if (!spec.ok()) {
    return 2;
  }
  auto build = avant::ahr::build_machine(spec.value());
  if (!build.ok()) {
    return 3;
  }
  std::cout << avant::ahr::to_json(build.value()) << "\n";
  return build.value().accepted ? 0 : 4;
}
```

## 2. C ABI: validate a machine from a native caller

```c
#include <stdio.h>
#include <string.h>

#include "avant/capi/avant.h"

int main(void) {
  avant_error error;
  memset(&error, 0, sizeof(error));
  error.struct_size = sizeof(error);
  error.abi_version = AVANT_CAPI_ABI_VERSION;

  avant_engine* engine = NULL;
  if (avant_engine_create(&engine, &error) != AVANT_STATUS_OK) {
    fprintf(stderr, "%s\n", error.message);
    return 1;
  }

  const char* document =
      "{\"schema\":\"avant.ahr/v1\",\"id\":\"ahr:c-example\","
      "\"cpu\":{\"units\":[{\"id\":\"cpu:0\",\"vcpus\":2,\"threads\":1}]},"
      "\"memory\":{\"spaces\":[{\"id\":\"ram:0\",\"domain\":\"host_ram\","
      "\"bytes\":4194304}]}}";

  char* report = NULL;
  avant_status status = avant_engine_validate_ahr_json(
      engine, document, strlen(document), &report, &error);
  if (status != AVANT_STATUS_OK) {
    fprintf(stderr, "%s\n", error.message);
    return 2;
  }
  printf("%s\n", report);
  avant_string_free(report);
  avant_engine_destroy(engine);
  return 0;
}
```

## 3. Python: measure and execute

```python
import avant

print(avant.__version__)
capabilities = avant.Capabilities.discover()
print(capabilities.cpu.logical_cores, capabilities.backends)

document = """
{
  "schema": "avant.ahr/v1",
  "id": "ahr:python-example",
  "cpu": {"units": [{"id": "cpu:0", "kind": "matrix",
                     "vcpus": 2, "threads": 1}]},
  "memory": {"spaces": [{"id": "ram:0", "domain": "host_ram",
                         "bytes": 8388608}]}
}
"""
spec = avant.parse_ahr_machine(document)
validation = avant.validate_ahr_machine(spec)
print(validation.valid, validation.capacity.unavailable.memory_bytes)

build = avant.build_ahr_machine(spec)
report = avant.execute_ahr_machine(build, "matmul", "uint64", 32, 1, 0)
print(report.succeeded, report.wall_time_us)
```

## 4. Python: tensor workload

```python
import avant

engine = avant.MemoryEngine(64 * 1024 * 1024)
a = avant.Tensor.from_values([1, 2, 3, 4], shape=[2, 2], dtype="u64",
                             memory=engine)
b = avant.Tensor.from_values([5, 6, 7, 8], shape=[2, 2], dtype="u64",
                             memory=engine)
result = avant.execute_operation("matmul", [a, b], memory=engine)
print(result.values)
```

## 5. Python: experimental evolution

```python
import avant

request = avant.EvolutionRequest()
request.workload = "inference"
request.matrix_size = 64
report = avant.evolve_architecture(request)
print(report.recommended_candidate)
```

## Fixtures

`tests/fixtures/` contains `avant.ahr/v1`, `avant.architecture/v1`,
`avant.workload/v1`, profile and capability documents used by the unit suite.
