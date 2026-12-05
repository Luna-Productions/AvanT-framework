# Examples

The 0.3.0 foundation has real fabric, planning and CPU execution paths. The current commands are:

```bash
# Measured host capability report
avant doctor
avant doctor --json

# Measured logical AI fabric
avant fabric
avant fabric --json

# Advisory feasibility plan
avant plan --cpu-cores 4 --ram-gb 16
avant plan --cpu-cores 4 --ram-gb 16 --json
avant plan --cpu-cores 4 --ram-mb 512 --json

# A GPU request is rejected in this milestone
avant plan --cpu-cores 4 --ram-gb 16 --gpu-count 1 --vram-gb 24

# Deterministic CPU matrix multiplication with measured output
avant run
avant run --matrix-size 256 --threads 2
avant run --matrix-size 256 --threads 2 --ram-mb 64 --json
```

The GPU plan exits with code `2` and explains that no GPU backend is implemented. It does not
substitute host RAM for VRAM.

The run command exits `0` on success, `2` when the request is infeasible or resource-limited,
`3` when accepted execution fails, `64` for invalid usage and `70` for initialization failure.
It does not claim GPU, device-memory or host-wide telemetry.
