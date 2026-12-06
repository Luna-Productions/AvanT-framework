# Contributing to AvanT

## Before you start

- Read [the foundation report](docs/foundation-report.md) and [architecture](docs/architecture.md).
- Check [the roadmap](docs/roadmap.md) for current scope.
- Do not describe a proposed feature as implemented.
- Do not add a fake backend, placeholder GPU probe or simulated performance number.

## Build and test

```bash
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
./tests/install/test_distribution.sh
```

For warnings as errors:

```bash
cmake --preset dev -DAVANT_WARNINGS_AS_ERRORS=ON
cmake --build --preset dev
```

## Code style

- C++20, 4-space indentation, 100-column limit.
- Follow `.clang-format` and `.clang-tidy`.
- Public headers under `include/avant/`; implementations under `src/`.
- No vendor SDK headers in public AvanT headers.
- Use `Status`/`Result<T>` for fallible public APIs.
- Add tests for new behavior.
- Distribution changes must keep the native CLI authoritative; do not add a second CLI or
  install-time download.

## Documentation

Update the status table and the relevant document when behavior changes. If a feature is not
implemented, label it **Proposed** or **Research required**. If a capability is not physically
available, say so.

## Pull requests

- Keep changes focused.
- Explain the problem, the approach and the verification.
- Include test output.
- Call out compatibility or security impact.
- Do not commit build output, editor state or secrets.
- Do not push to a branch or open a pull request unless asked.

## Licensing

By contributing, you agree that your contribution is licensed under the Apache License 2.0.
