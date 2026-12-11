// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

//! Safe Rust bindings for the AvanT C ABI.
//!
//! The bindings load `libavant` through the linker and keep the C ABI as the
//! only native contract. Build the native library first, then set
//! `AVANT_CAPI_LIB_DIR` to the directory containing it when it is not in the
//! repository's `build/dev` directory.

use std::ffi::{CStr, CString};
use std::fmt;
use std::os::raw::c_char;
use std::ptr;

pub const ABI_VERSION: u32 = 1;
pub const ERROR_MESSAGE_CAPACITY: usize = 512;
pub const CAPABILITY_CPU: u32 = 1;
pub const CAPABILITY_SOFTWARE_GPU: u32 = 2;
pub const CAPABILITY_PHYSICAL_GPU: u32 = 4;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Status {
    Ok,
    InvalidArgument,
    Unsupported,
    NotFound,
    ResourceExhausted,
    Unavailable,
    Internal,
    VersionMismatch,
    Unknown(i32),
}

impl Status {
    fn from_raw(value: i32) -> Self {
        match value {
            0 => Self::Ok,
            1 => Self::InvalidArgument,
            2 => Self::Unsupported,
            3 => Self::NotFound,
            4 => Self::ResourceExhausted,
            5 => Self::Unavailable,
            6 => Self::Internal,
            7 => Self::VersionMismatch,
            other => Self::Unknown(other),
        }
    }

    pub fn name(self) -> &'static str {
        match self {
            Self::Ok => "ok",
            Self::InvalidArgument => "invalid_argument",
            Self::Unsupported => "unsupported",
            Self::NotFound => "not_found",
            Self::ResourceExhausted => "resource_exhausted",
            Self::Unavailable => "unavailable",
            Self::Internal => "internal",
            Self::VersionMismatch => "version_mismatch",
            Self::Unknown(_) => "unknown",
        }
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Error {
    pub status: Status,
    pub message: String,
}

impl Error {
    pub fn new(status: Status, message: impl Into<String>) -> Self {
        Self {
            status,
            message: message.into(),
        }
    }
}

impl fmt::Display for Error {
    fn fmt(&self, formatter: &mut fmt::Formatter<'_>) -> fmt::Result {
        if self.message.is_empty() {
            write!(formatter, "AvanT {} error", self.status.name())
        } else {
            write!(
                formatter,
                "AvanT {} error: {}",
                self.status.name(),
                self.message
            )
        }
    }
}

impl std::error::Error for Error {}

#[derive(Debug, Clone, Copy, PartialEq)]
pub struct Capabilities {
    pub logical_cores: u32,
    pub affinity_cores: u32,
    pub effective_cores: f64,
    pub memory_total_bytes: u64,
    pub memory_available_bytes: u64,
    pub backend_count: u32,
    pub flags: u32,
    pub physical_gpu_count: u32,
}

impl Capabilities {
    pub fn has_cpu(self) -> bool {
        self.flags & CAPABILITY_CPU != 0
    }

    pub fn has_software_gpu(self) -> bool {
        self.flags & CAPABILITY_SOFTWARE_GPU != 0
    }

    pub fn has_physical_gpu(self) -> bool {
        self.flags & CAPABILITY_PHYSICAL_GPU != 0
    }
}

#[derive(Debug)]
pub struct AhrBuildResult {
    pub machine: Option<Machine>,
    pub report_json: String,
}

impl AhrBuildResult {
    pub fn accepted(&self) -> bool {
        self.machine.is_some()
    }
}

mod ffi {
    use super::{ABI_VERSION, ERROR_MESSAGE_CAPACITY};
    use std::os::raw::c_char;

    #[repr(C)]
    pub struct AvantError {
        pub struct_size: u32,
        pub abi_version: u32,
        pub status: i32,
        pub message: [c_char; ERROR_MESSAGE_CAPACITY],
    }

    impl AvantError {
        pub fn new() -> Self {
            Self {
                struct_size: std::mem::size_of::<Self>() as u32,
                abi_version: ABI_VERSION,
                status: 0,
                message: [0; ERROR_MESSAGE_CAPACITY],
            }
        }

        pub fn message(&self) -> String {
            let bytes: Vec<u8> = self
                .message
                .iter()
                .take_while(|value| **value != 0)
                .map(|value| *value as u8)
                .collect();
            String::from_utf8_lossy(&bytes).into_owned()
        }
    }

    #[repr(C)]
    pub struct AvantCapabilities {
        pub struct_size: u32,
        pub abi_version: u32,
        pub logical_cores: u32,
        pub affinity_cores: u32,
        pub effective_cores: f64,
        pub memory_total_bytes: u64,
        pub memory_available_bytes: u64,
        pub backend_count: u32,
        pub flags: u32,
        pub physical_gpu_count: u32,
    }

    impl AvantCapabilities {
        pub fn new() -> Self {
            Self {
                struct_size: std::mem::size_of::<Self>() as u32,
                abi_version: ABI_VERSION,
                logical_cores: 0,
                affinity_cores: 0,
                effective_cores: 0.0,
                memory_total_bytes: 0,
                memory_available_bytes: 0,
                backend_count: 0,
                flags: 0,
                physical_gpu_count: 0,
            }
        }
    }

    #[repr(C)]
    pub struct AvantEngine {
        _private: [u8; 0],
    }

    #[repr(C)]
    pub struct AvantMachine {
        _private: [u8; 0],
    }

    extern "C" {
        pub fn avant_capi_abi_version() -> u32;
        pub fn avant_capi_version_string() -> *const c_char;
        pub fn avant_version_json(out_json: *mut *mut c_char, error: *mut AvantError) -> i32;
        pub fn avant_engine_create(
            out_engine: *mut *mut AvantEngine,
            error: *mut AvantError,
        ) -> i32;
        pub fn avant_engine_destroy(engine: *mut AvantEngine);
        pub fn avant_engine_capabilities(
            engine: *mut AvantEngine,
            out_capabilities: *mut AvantCapabilities,
            error: *mut AvantError,
        ) -> i32;
        pub fn avant_engine_capabilities_json(
            engine: *mut AvantEngine,
            out_json: *mut *mut c_char,
            error: *mut AvantError,
        ) -> i32;
        pub fn avant_engine_devices_json(
            engine: *mut AvantEngine,
            out_json: *mut *mut c_char,
            error: *mut AvantError,
        ) -> i32;
        pub fn avant_engine_validate_ahr_json(
            engine: *mut AvantEngine,
            document: *const c_char,
            length: usize,
            out_json: *mut *mut c_char,
            error: *mut AvantError,
        ) -> i32;
        pub fn avant_engine_build_ahr_json(
            engine: *mut AvantEngine,
            document: *const c_char,
            length: usize,
            out_machine: *mut *mut AvantMachine,
            out_json: *mut *mut c_char,
            error: *mut AvantError,
        ) -> i32;
        pub fn avant_machine_report_json(
            machine: *mut AvantMachine,
            out_json: *mut *mut c_char,
            error: *mut AvantError,
        ) -> i32;
        pub fn avant_machine_capacity_json(
            machine: *mut AvantMachine,
            out_json: *mut *mut c_char,
            error: *mut AvantError,
        ) -> i32;
        pub fn avant_machine_execute(
            machine: *mut AvantMachine,
            operation: *const c_char,
            dtype: *const c_char,
            matrix_size: u32,
            threads: u32,
            timeout_ms: u64,
            out_json: *mut *mut c_char,
            error: *mut AvantError,
        ) -> i32;
        pub fn avant_machine_execute_json(
            machine: *mut AvantMachine,
            document: *const c_char,
            length: usize,
            out_json: *mut *mut c_char,
            error: *mut AvantError,
        ) -> i32;
        pub fn avant_machine_destroy(machine: *mut AvantMachine);
        pub fn avant_string_free(string: *mut c_char);
    }
}

fn native_error(error: &ffi::AvantError) -> Error {
    let status = Status::from_raw(error.status);
    let message = error.message();
    Error::new(
        status,
        if message.is_empty() {
            status.name().to_owned()
        } else {
            message
        },
    )
}

fn internal_error(message: impl Into<String>) -> Error {
    Error::new(Status::Internal, message)
}

unsafe fn take_string(value: *mut c_char) -> Result<String, Error> {
    if value.is_null() {
        return Err(internal_error("AvanT returned a NULL JSON string"));
    }
    let text = CStr::from_ptr(value).to_string_lossy().into_owned();
    ffi::avant_string_free(value);
    Ok(text)
}

pub fn abi_version() -> u32 {
    unsafe { ffi::avant_capi_abi_version() }
}

pub fn version_string() -> String {
    unsafe {
        let value = ffi::avant_capi_version_string();
        if value.is_null() {
            String::new()
        } else {
            CStr::from_ptr(value).to_string_lossy().into_owned()
        }
    }
}

pub fn version_json() -> Result<String, Error> {
    let mut error = ffi::AvantError::new();
    let mut output = ptr::null_mut();
    let status = unsafe { ffi::avant_version_json(&mut output, &mut error) };
    if status != 0 {
        return Err(native_error(&error));
    }
    unsafe { take_string(output) }
}

fn document_cstring(document: &str) -> Result<CString, Error> {
    CString::new(document)
        .map_err(|_| Error::new(Status::InvalidArgument, "document contains a NUL byte"))
}

fn name_cstring(name: &str) -> Result<CString, Error> {
    CString::new(name).map_err(|_| Error::new(Status::InvalidArgument, "name contains a NUL byte"))
}

#[derive(Debug)]
pub struct Engine {
    raw: *mut ffi::AvantEngine,
}

impl Engine {
    pub fn new() -> Result<Self, Error> {
        let runtime = abi_version();
        if runtime != ABI_VERSION {
            return Err(Error::new(
                Status::VersionMismatch,
                format!("AvanT C ABI {runtime} does not match the binding ABI {ABI_VERSION}"),
            ));
        }

        let mut error = ffi::AvantError::new();
        let mut raw = ptr::null_mut();
        let status = unsafe { ffi::avant_engine_create(&mut raw, &mut error) };
        if status != 0 {
            return Err(native_error(&error));
        }
        if raw.is_null() {
            return Err(internal_error("AvanT returned a NULL engine handle"));
        }
        Ok(Self { raw })
    }

    pub fn capabilities(&self) -> Result<Capabilities, Error> {
        let mut error = ffi::AvantError::new();
        let mut capabilities = ffi::AvantCapabilities::new();
        let status =
            unsafe { ffi::avant_engine_capabilities(self.raw, &mut capabilities, &mut error) };
        if status != 0 {
            return Err(native_error(&error));
        }
        Ok(Capabilities {
            logical_cores: capabilities.logical_cores,
            affinity_cores: capabilities.affinity_cores,
            effective_cores: capabilities.effective_cores,
            memory_total_bytes: capabilities.memory_total_bytes,
            memory_available_bytes: capabilities.memory_available_bytes,
            backend_count: capabilities.backend_count,
            flags: capabilities.flags,
            physical_gpu_count: capabilities.physical_gpu_count,
        })
    }

    pub fn capabilities_json(&self) -> Result<String, Error> {
        let mut error = ffi::AvantError::new();
        let mut output = ptr::null_mut();
        let status =
            unsafe { ffi::avant_engine_capabilities_json(self.raw, &mut output, &mut error) };
        if status != 0 {
            return Err(native_error(&error));
        }
        unsafe { take_string(output) }
    }

    pub fn devices_json(&self) -> Result<String, Error> {
        let mut error = ffi::AvantError::new();
        let mut output = ptr::null_mut();
        let status = unsafe { ffi::avant_engine_devices_json(self.raw, &mut output, &mut error) };
        if status != 0 {
            return Err(native_error(&error));
        }
        unsafe { take_string(output) }
    }

    pub fn validate_ahr(&self, document: &str) -> Result<String, Error> {
        let document = document_cstring(document)?;
        let mut error = ffi::AvantError::new();
        let mut output = ptr::null_mut();
        let status = unsafe {
            ffi::avant_engine_validate_ahr_json(
                self.raw,
                document.as_ptr(),
                document.as_bytes().len(),
                &mut output,
                &mut error,
            )
        };
        if status != 0 {
            return Err(native_error(&error));
        }
        unsafe { take_string(output) }
    }

    pub fn build_ahr(&self, document: &str) -> Result<AhrBuildResult, Error> {
        let document = document_cstring(document)?;
        let mut error = ffi::AvantError::new();
        let mut machine = ptr::null_mut();
        let mut output = ptr::null_mut();
        let status = unsafe {
            ffi::avant_engine_build_ahr_json(
                self.raw,
                document.as_ptr(),
                document.as_bytes().len(),
                &mut machine,
                &mut output,
                &mut error,
            )
        };

        let report = if output.is_null() {
            None
        } else {
            match unsafe { take_string(output) } {
                Ok(report) => Some(report),
                Err(error) => {
                    if !machine.is_null() {
                        unsafe { ffi::avant_machine_destroy(machine) };
                    }
                    return Err(error);
                }
            }
        };

        if status == 0 {
            if machine.is_null() {
                return Err(internal_error(
                    "AvanT accepted a machine but returned a NULL handle",
                ));
            }
            return Ok(AhrBuildResult {
                machine: Some(Machine { raw: machine }),
                report_json: report.unwrap_or_default(),
            });
        }

        if !machine.is_null() {
            unsafe { ffi::avant_machine_destroy(machine) };
        }

        // A rejected machine still produces a build report. Only report-less
        // failures (for example a malformed document) are errors.
        if matches!(status, 1 | 2) {
            if let Some(report) = report {
                return Ok(AhrBuildResult {
                    machine: None,
                    report_json: report,
                });
            }
        }
        Err(native_error(&error))
    }
}

impl Drop for Engine {
    fn drop(&mut self) {
        if !self.raw.is_null() {
            unsafe { ffi::avant_engine_destroy(self.raw) };
            self.raw = ptr::null_mut();
        }
    }
}

#[derive(Debug)]
pub struct Machine {
    raw: *mut ffi::AvantMachine,
}

impl Machine {
    pub fn report_json(&self) -> Result<String, Error> {
        let mut error = ffi::AvantError::new();
        let mut output = ptr::null_mut();
        let status = unsafe { ffi::avant_machine_report_json(self.raw, &mut output, &mut error) };
        if status != 0 {
            return Err(native_error(&error));
        }
        unsafe { take_string(output) }
    }

    pub fn capacity_json(&self) -> Result<String, Error> {
        let mut error = ffi::AvantError::new();
        let mut output = ptr::null_mut();
        let status = unsafe { ffi::avant_machine_capacity_json(self.raw, &mut output, &mut error) };
        if status != 0 {
            return Err(native_error(&error));
        }
        unsafe { take_string(output) }
    }

    pub fn execute(
        &self,
        operation: &str,
        dtype: &str,
        matrix_size: u32,
        threads: u32,
        timeout_ms: u64,
    ) -> Result<String, Error> {
        let operation = name_cstring(operation)?;
        let dtype = name_cstring(dtype)?;
        let mut error = ffi::AvantError::new();
        let mut output = ptr::null_mut();
        let status = unsafe {
            ffi::avant_machine_execute(
                self.raw,
                operation.as_ptr(),
                dtype.as_ptr(),
                matrix_size,
                threads,
                timeout_ms,
                &mut output,
                &mut error,
            )
        };
        if status != 0 {
            return Err(native_error(&error));
        }
        unsafe { take_string(output) }
    }

    pub fn execute_json(&self, document: &str) -> Result<String, Error> {
        let document = document_cstring(document)?;
        let mut error = ffi::AvantError::new();
        let mut output = ptr::null_mut();
        let status = unsafe {
            ffi::avant_machine_execute_json(
                self.raw,
                document.as_ptr(),
                document.as_bytes().len(),
                &mut output,
                &mut error,
            )
        };
        if status != 0 {
            return Err(native_error(&error));
        }
        unsafe { take_string(output) }
    }
}

impl Drop for Machine {
    fn drop(&mut self) {
        if !self.raw.is_null() {
            unsafe { ffi::avant_machine_destroy(self.raw) };
            self.raw = ptr::null_mut();
        }
    }
}
