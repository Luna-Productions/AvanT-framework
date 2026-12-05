#!/usr/bin/env python3
# Copyright 2026 Neko AI
# SPDX-License-Identifier: Apache-2.0
"""End-to-end schema check for avant_probe --json.

The C++ tests check individual pieces; this test runs the real binary and
validates the contract a machine-readable consumer depends on.
"""

import json
import subprocess
import sys

REQUIRED_BACKENDS = {"host_cpu", "cuda", "hip", "vulkan"}
REQUIRED_BOUNDARY_WORDS = ("physical", "logical", "simulated")


def fail(message):
    print(f"schema check failed: {message}", file=sys.stderr)
    raise SystemExit(1)


def main(argv):
    if len(argv) != 2:
        fail("usage: validate_json.py <path-to-avant_probe>")

    completed = subprocess.run([argv[1], "--json"], capture_output=True, text=True, check=False)
    if completed.returncode != 0:
        fail(f"avant_probe exited with {completed.returncode}: {completed.stderr}")

    try:
        report = json.loads(completed.stdout)
    except json.JSONDecodeError as error:
        fail(f"output is not valid JSON: {error}")

    if report.get("schema_version") != "1":
        fail("unexpected schema_version")

    avant = report.get("avant", {})
    if not avant.get("version") or avant.get("release_stage") != "foundation":
        fail("avant block is incomplete")

    host = report.get("host", {})
    if host.get("cpu", {}).get("logical_cores", 0) < 1:
        fail("host.cpu.logical_cores must be at least 1")
    if host.get("discovery") not in {"implemented", "partial"}:
        fail("host.discovery must be implemented or partial")

    backends = report.get("backends", [])
    if {entry.get("backend") for entry in backends} != REQUIRED_BACKENDS:
        fail(f"expected backends {sorted(REQUIRED_BACKENDS)}")

    for entry in backends:
        if entry.get("execution") != "proposed":
            fail(f"{entry.get('backend')}: execution must be 'proposed' in 0.1.0")
        if entry.get("availability") == "unavailable" and entry.get("devices"):
            fail(f"{entry.get('backend')}: unavailable backend reported devices")
        if not entry.get("detail"):
            fail(f"{entry.get('backend')}: detail must explain the observation")

    if report.get("logical_devices"):
        fail("0.1.0 does not create logical devices")

    capabilities = report.get("capabilities", [])
    if len(capabilities) < 15:
        fail("capability ledger is unexpectedly small")
    for capability in capabilities:
        for key in ("id", "maturity", "evidence", "summary"):
            if key not in capability:
                fail(f"capability entry missing '{key}'")
        if capability["maturity"] in {"implemented", "partial"} and not capability["evidence"]:
            fail(f"{capability['id']}: evidence is required")

    boundaries = " ".join(report.get("boundaries", [])).lower()
    for word in REQUIRED_BOUNDARY_WORDS:
        if word not in boundaries:
            fail(f"boundaries must mention '{word}'")

    print(f"schema ok: {len(backends)} backends, {len(capabilities)} capabilities")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
