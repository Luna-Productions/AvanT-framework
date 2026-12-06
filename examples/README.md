# Examples

The 0.3.0 branch includes measured fabric, planning, CPU execution, artificial
hardware construction and tensor workload execution.

```bash
# Measured host capability report
avant doctor
avant doctor --json

# Measured logical AI fabric
avant fabric
avant fabric --json

# Artificial devices, operations and processing-unit kinds
avant hardware
avant hardware --json
avant hardware operations --json
avant hardware components --json

# Advisory feasibility plan
avant plan --cpu-cores 4 --ram-gb 16 --workload cpu-tensor --framework native-cli
avant plan --cpu-cores 4 --ram-gb 16 --json

# A GPU request is rejected in this milestone
avant plan --cpu-cores 4 --ram-gb 16 --gpu-count 1 --vram-gb 24

# Deterministic CPU matrix multiplication with measured output
avant run --matrix-size 256 --threads 2
avant run --matrix-size 256 --threads 2 --ram-mb 64 --json

# Construct and execute a CPU architecture
avant hardware construct --spec tests/fixtures/architecture-cpu-v1.json
avant hardware execute --spec tests/fixtures/architecture-cpu-v1.json \
  --matrix-size 32 --threads 2 --json

# Execute a heterogeneous tensor graph in host-backed tensor memory
avant hardware execute --spec tests/fixtures/heterogeneous-architecture.json \
  --workload tests/fixtures/workload-attention.json \
  --memory-space tensor:0 --threads 2 --json

# Compare architectures with real local measurements
avant evolve --workload attention --operation attention --dtype f64 --matrix-size 64
avant evolve --workload attention --operation attention --dtype f64 --matrix-size 64 --json
```

The GPU plan exits with code `2` and explains that no GPU backend is implemented.
It does not substitute host RAM for VRAM. The evolution engine reports a
recommendation; it never applies one without user approval.

The run command exits `0` on success, `2` when the request is infeasible or
resource-limited, `3` when accepted execution fails, `64` for invalid usage and
`70` for initialization failure. It does not claim GPU, device-memory or
host-wide telemetry.
