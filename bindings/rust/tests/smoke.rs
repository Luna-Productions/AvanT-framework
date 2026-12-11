// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

use avant::{abi_version, version_json, Engine, Status, ABI_VERSION};

const MACHINE: &str = r#"{
  "schema": "avant.ahr/v1",
  "id": "ahr:rust-binding",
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
}"#;

#[test]
fn engine_reports_measured_capabilities() {
    assert_eq!(abi_version(), ABI_VERSION);
    let engine = Engine::new().expect("engine");
    let capabilities = engine.capabilities().expect("capabilities");
    assert!(capabilities.logical_cores > 0);
    assert!(capabilities.has_cpu());
    assert_eq!(
        capabilities.has_physical_gpu(),
        capabilities.physical_gpu_count > 0
    );
    let capabilities_json = engine.capabilities_json().unwrap();
    assert!(capabilities_json.contains("avant.capabilities/v1"));
    assert!(capabilities_json.contains("\"gpus\""));
    assert!(engine.devices_json().unwrap().contains("avant.device/v1"));
    assert!(version_json().unwrap().contains("avant.version/v1"));
}

#[test]
fn ahr_machine_validates_builds_and_executes() {
    let engine = Engine::new().expect("engine");
    let validation = engine.validate_ahr(MACHINE).expect("validation");
    assert!(validation.contains("avant.ahr-validation/v1"));
    assert!(validation.contains("\"valid\": true"));

    let build = engine.build_ahr(MACHINE).expect("build");
    assert!(build.accepted());
    assert!(build.report_json.contains("avant.ahr-build/v1"));
    let machine = build.machine.expect("machine");

    assert!(machine
        .report_json()
        .unwrap()
        .contains("avant.ahr-build/v1"));
    assert!(machine
        .capacity_json()
        .unwrap()
        .contains("avant.ahr-capacity/v1"));

    let execution = machine
        .execute("matmul", "uint64", 8, 1, 0)
        .expect("execution");
    assert!(execution.contains("avant.execution/v1"));
    assert!(execution.contains("\"succeeded\": true"));
}

#[test]
fn rejected_machine_keeps_its_build_report() {
    let engine = Engine::new().expect("engine");
    let overcommit = r#"{
      "schema": "avant.ahr/v1",
      "id": "ahr:rust-overcommit",
      "cpu": {
        "units": [
          {
            "id": "cpu:0",
            "kind": "matrix",
            "vcpus": 1,
            "threads": 1,
            "operations": ["matmul"],
            "dtypes": ["uint64"]
          }
        ]
      },
      "memory": {
        "spaces": [
          { "id": "ram:0", "domain": "host_ram", "bytes": 1099511627776 }
        ]
      }
    }"#;

    let build = engine.build_ahr(overcommit).expect("build report");
    assert!(!build.accepted());
    assert!(build.report_json.contains("avant.ahr-build/v1"));
    assert!(build.report_json.contains("\"accepted\": false"));
}

#[test]
fn malformed_document_is_an_error() {
    let engine = Engine::new().expect("engine");
    let error = engine
        .validate_ahr(r#"{"schema":"avant.ahr/v2","id":"bad"}"#)
        .expect_err("bad schema must fail");
    assert_eq!(error.status, Status::InvalidArgument);
    assert!(!error.message.is_empty());
}

#[test]
fn unknown_operation_is_an_error() {
    let engine = Engine::new().expect("engine");
    let build = engine.build_ahr(MACHINE).expect("build");
    let machine = build.machine.expect("machine");
    let error = machine
        .execute("not-a-real-operation", "uint64", 8, 1, 0)
        .expect_err("unknown operation must fail");
    assert_eq!(error.status, Status::Unsupported);
}
