// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

use std::env;
use std::path::PathBuf;

fn main() {
    println!("cargo:rerun-if-env-changed=AVANT_CAPI_LIB_DIR");

    let directory = env::var_os("AVANT_CAPI_LIB_DIR")
        .map(PathBuf::from)
        .unwrap_or_else(|| {
            PathBuf::from(env!("CARGO_MANIFEST_DIR"))
                .join("../..")
                .join("build/dev")
        });

    if directory.is_dir() {
        let directory = directory.display().to_string();
        println!("cargo:rustc-link-search=native={directory}");
        if env::var("CARGO_CFG_TARGET_FAMILY").as_deref() == Ok("unix") {
            println!("cargo:rustc-link-arg=-Wl,-rpath,{directory}");
        }
    } else {
        println!(
            "cargo:warning=AvanT native library directory not found at {}; \
             set AVANT_CAPI_LIB_DIR to the directory containing libavant",
            directory.display()
        );
    }

    println!("cargo:rustc-link-lib=dylib=avant");
}
