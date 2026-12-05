# Examples

The 0.1.0 foundation has no workload execution examples. The current commands are:

```bash
# Measured host capability report
avant doctor
avant doctor --json

# Advisory feasibility plan
avant plan --cpu-cores 4 --ram-gb 16
avant plan --cpu-cores 4 --ram-gb 16 --json

# A GPU request is rejected in this milestone
avant plan --cpu-cores 4 --ram-gb 16 --gpu-count 1 --vram-gb 24
```

The last command exits with code `2` and explains that no GPU backend is implemented. It does
not substitute host RAM for VRAM.

Execution examples will be added only after the CPU runtime and a real backend exist.
