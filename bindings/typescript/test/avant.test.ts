// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

import assert from 'node:assert/strict';
import test from 'node:test';
import {
  ABI_VERSION,
  AvantEngine,
  AvantError,
  AvantStatus,
  abiVersion,
  versionJson,
} from '../src/index.js';

const MACHINE = `{
  "schema": "avant.ahr/v1",
  "id": "ahr:typescript-binding",
  "cpu": {
    "units": [
      {
        "id": "cpu:0",
        "kind": "matrix",
        "vcpus": 2,
        "threads": 1,
        "operations": ["matmul"],
        "dtypes": ["uint64"]
      }
    ]
  },
  "memory": {
    "spaces": [
      { "id": "ram:0", "domain": "host_ram", "bytes": 8388608 }
    ]
  }
}`;

test('ABI and version reports are available before engine creation', () => {
  assert.equal(abiVersion(), ABI_VERSION);
  assert.match(versionJson(), /avant\.version\/v1/);
});

test('engine reports measured capabilities', () => {
  const engine = AvantEngine.create();
  try {
    const capabilities = engine.capabilities();
    assert.ok(capabilities.logicalCores > 0);
    assert.equal(capabilities.hasCpu, true);
    assert.equal(
      capabilities.hasPhysicalGpu,
      capabilities.physicalGpuCount > 0,
    );
    assert.match(engine.capabilitiesJson(), /avant\.capabilities\/v1/);
    assert.match(engine.capabilitiesJson(), /"gpus"/);
    assert.match(engine.devicesJson(), /avant\.device\/v1/);
  } finally {
    engine.dispose();
  }
});

test('AHNR machine validates, builds and executes', () => {
  const engine = AvantEngine.create();
  try {
    const validation = engine.validateAhr(MACHINE);
    assert.match(validation, /avant\.ahr-validation\/v1/);
    assert.match(validation, /"valid": true/);

    const build = engine.buildAhr(MACHINE);
    assert.equal(build.accepted, true);
    assert.match(build.reportJson, /avant\.ahr-build\/v1/);
    const machine = build.machine;
    assert.ok(machine);
    try {
      assert.match(machine.reportJson(), /avant\.ahr-build\/v1/);
      assert.match(machine.capacityJson(), /avant\.ahr-capacity\/v1/);
      const execution = machine.execute('matmul', 'uint64', 8, 1, 0);
      assert.match(execution, /avant\.execution\/v1/);
      assert.match(execution, /"succeeded": true/);
    } finally {
      machine.dispose();
    }
  } finally {
    engine.dispose();
  }
});

test('rejected machines keep their build report', () => {
  const engine = AvantEngine.create();
  try {
    const overcommit = MACHINE.replace('8388608', '1099511627776');
    const build = engine.buildAhr(overcommit);
    assert.equal(build.accepted, false);
    assert.equal(build.machine, null);
    assert.match(build.reportJson, /avant\.ahr-build\/v1/);
    assert.match(build.reportJson, /"accepted": false/);
  } finally {
    engine.dispose();
  }
});

test('malformed documents raise a typed error', () => {
  const engine = AvantEngine.create();
  try {
    assert.throws(
      () => engine.validateAhr('{"schema":"avant.ahr/v2","id":"bad"}'),
      (error: unknown) =>
        error instanceof AvantError && error.status === AvantStatus.InvalidArgument,
    );
  } finally {
    engine.dispose();
  }
});

test('disposed handles are rejected', () => {
  const engine = AvantEngine.create();
  engine.dispose();
  assert.throws(
    () => engine.capabilities(),
    (error: unknown) =>
      error instanceof AvantError && error.status === AvantStatus.InvalidArgument,
  );
});
