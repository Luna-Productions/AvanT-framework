use std::ffi::{CStr, CString};
use std::os::raw::c_char;
use std::ptr;

#[repr(C)]
#[derive(Clone, Copy, PartialEq, Eq)]
enum AvantStatus {
    Ok = 0,
    InvalidArgument = 1,
    Unsupported = 2,
    NotFound = 3,
    ResourceExhausted = 4,
    Unavailable = 5,
    Internal = 6,
    VersionMismatch = 7,
}

const AVANT_ERROR_MESSAGE_CAPACITY: usize = 512;
const AVANT_CAPI_ABI_VERSION: u32 = 1;
const AVANT_CAPABILITY_CPU: u32 = 1;
const AVANT_CAPABILITY_PHYSICAL_GPU: u32 = 4;

#[repr(C)]
struct AvantError {
    struct_size: u32,
    abi_version: u32,
    status: AvantStatus,
    message: [c_char; AVANT_ERROR_MESSAGE_CAPACITY],
}

impl AvantError {
    fn new() -> Self {
        AvantError {
            struct_size: std::mem::size_of::<AvantError>() as u32,
            abi_version: AVANT_CAPI_ABI_VERSION,
            status: AvantStatus::Ok,
            message: [0; AVANT_ERROR_MESSAGE_CAPACITY],
        }
    }

    fn message(&self) -> String {
        unsafe { CStr::from_ptr(self.message.as_ptr()) }
            .to_string_lossy()
            .into_owned()
    }
}

#[repr(C)]
struct AvantCapabilities {
    struct_size: u32,
    abi_version: u32,
    logical_cores: u32,
    affinity_cores: u32,
    effective_cores: f64,
    memory_total_bytes: u64,
    memory_available_bytes: u64,
    backend_count: u32,
    flags: u32,
    physical_gpu_count: u32,
}

impl AvantCapabilities {
    fn new() -> Self {
        AvantCapabilities {
            struct_size: std::mem::size_of::<AvantCapabilities>() as u32,
            abi_version: AVANT_CAPI_ABI_VERSION,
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
struct AvantEngine {
    _private: [u8; 0],
}

#[repr(C)]
struct AvantMachine {
    _private: [u8; 0],
}

#[link(name = "avant")]
extern "C" {
    fn avant_capi_abi_version() -> u32;
    fn avant_capi_version_string() -> *const c_char;
    fn avant_version_json(
        out_json: *mut *mut c_char,
        error: *mut AvantError,
    ) -> AvantStatus;
    fn avant_engine_create(
        out_engine: *mut *mut AvantEngine,
        error: *mut AvantError,
    ) -> AvantStatus;
    fn avant_engine_destroy(engine: *mut AvantEngine);
    fn avant_engine_capabilities(
        engine: *mut AvantEngine,
        out_capabilities: *mut AvantCapabilities,
        error: *mut AvantError,
    ) -> AvantStatus;
    fn avant_engine_capabilities_json(
        engine: *mut AvantEngine,
        out_json: *mut *mut c_char,
        error: *mut AvantError,
    ) -> AvantStatus;
    fn avant_engine_validate_ahr_json(
        engine: *mut AvantEngine,
        document: *const c_char,
        length: usize,
        out_json: *mut *mut c_char,
        error: *mut AvantError,
    ) -> AvantStatus;
    fn avant_engine_build_ahr_json(
        engine: *mut AvantEngine,
        document: *const c_char,
        length: usize,
        out_machine: *mut *mut AvantMachine,
        out_json: *mut *mut c_char,
        error: *mut AvantError,
    ) -> AvantStatus;
    fn avant_machine_execute(
        machine: *mut AvantMachine,
        operation: *const c_char,
        dtype: *const c_char,
        matrix_size: u32,
        threads: u32,
        timeout_ms: u64,
        out_json: *mut *mut c_char,
        error: *mut AvantError,
    ) -> AvantStatus;
    fn avant_machine_destroy(machine: *mut AvantMachine);
    fn avant_string_free(string: *mut c_char);
}

fn take_string(value: *mut c_char) -> String {
    assert!(!value.is_null(), "expected a non-NULL string");
    let text = unsafe { CStr::from_ptr(value) }
        .to_string_lossy()
        .into_owned();
    unsafe { avant_string_free(value) };
    text
}

fn main() -> Result<(), String> {
    unsafe {
        if avant_capi_abi_version() != AVANT_CAPI_ABI_VERSION {
            return Err("ABI version mismatch".into());
        }
        let version = CStr::from_ptr(avant_capi_version_string())
            .to_string_lossy()
            .into_owned();
        println!("avant-capi-smoke: engine version {version}");

        let mut error = AvantError::new();
        let mut version_json: *mut c_char = ptr::null_mut();
        if avant_version_json(&mut version_json, &mut error) != AvantStatus::Ok {
            return Err(format!("version JSON failed: {}", error.message()));
        }
        let version_document = take_string(version_json);
        if !version_document.contains("avant.version/v1") {
            return Err("version JSON is not versioned".into());
        }

        let mut engine: *mut AvantEngine = ptr::null_mut();
        if avant_engine_create(&mut engine, &mut error) != AvantStatus::Ok
            || engine.is_null()
        {
            return Err(format!("engine creation failed: {}", error.message()));
        }

        let mut capabilities = AvantCapabilities::new();
        if avant_engine_capabilities(engine, &mut capabilities, &mut error)
            != AvantStatus::Ok
        {
            return Err(format!(
                "capability probe failed: {}",
                error.message()
            ));
        }
        if capabilities.logical_cores == 0
            || (capabilities.flags & AVANT_CAPABILITY_CPU) == 0
        {
            return Err("capability probe did not report CPU capacity".into());
        }
        if (capabilities.physical_gpu_count > 0)
            != (capabilities.flags & AVANT_CAPABILITY_PHYSICAL_GPU != 0)
        {
            return Err("physical GPU count and capability flag disagree".into());
        }

        let mut json: *mut c_char = ptr::null_mut();
        if avant_engine_capabilities_json(engine, &mut json, &mut error)
            != AvantStatus::Ok
        {
            return Err(format!("capability JSON failed: {}", error.message()));
        }
        let capability_json = take_string(json);
        if !capability_json.contains("avant.capabilities/v1")
            || !capability_json.contains("\"gpus\"")
        {
            return Err("capability JSON is not versioned or lacks GPU discovery".into());
        }

        let document = CString::new(
            r#"{
                "schema":"avant.ahr/v1",
                "id":"ahr:rust-consumer",
                "cpu":{"units":[{"id":"cpu:0","kind":"matrix","vcpus":2,
                    "threads":1,"operations":["matmul"],
                    "dtypes":["uint64"]}]},
                "memory":{"spaces":[{"id":"ram:0","domain":"host_ram",
                    "bytes":8388608}]}
            }"#,
        )
        .map_err(|_| "document contains a NUL byte")?;

        let mut validation_json: *mut c_char = ptr::null_mut();
        if avant_engine_validate_ahr_json(
            engine,
            document.as_ptr(),
            document.as_bytes().len(),
            &mut validation_json,
            &mut error,
        ) != AvantStatus::Ok
        {
            return Err(format!("AHNR validation failed: {}", error.message()));
        }
        let validation = take_string(validation_json);
        if !validation.contains("avant.ahr-validation/v1")
            || !validation.contains("\"valid\": true")
        {
            return Err("AHNR validation did not accept the machine".into());
        }

        let mut machine: *mut AvantMachine = ptr::null_mut();
        let mut build_json: *mut c_char = ptr::null_mut();
        if avant_engine_build_ahr_json(
            engine,
            document.as_ptr(),
            document.as_bytes().len(),
            &mut machine,
            &mut build_json,
            &mut error,
        ) != AvantStatus::Ok
            || machine.is_null()
        {
            return Err(format!("AHNR build failed: {}", error.message()));
        }
        let build = take_string(build_json);
        if !build.contains("avant.ahr-build/v1")
            || !build.contains("\"accepted\": true")
        {
            return Err("AHNR build report is not accepted".into());
        }

        let operation = CString::new("matmul").unwrap();
        let dtype = CString::new("uint64").unwrap();
        let mut execution_json: *mut c_char = ptr::null_mut();
        if avant_machine_execute(
            machine,
            operation.as_ptr(),
            dtype.as_ptr(),
            8,
            1,
            0,
            &mut execution_json,
            &mut error,
        ) != AvantStatus::Ok
        {
            return Err(format!("execution failed: {}", error.message()));
        }
        let execution = take_string(execution_json);
        if !execution.contains("avant.execution/v1")
            || !execution.contains("\"succeeded\": true")
        {
            return Err("execution report did not succeed".into());
        }

        avant_machine_destroy(machine);
        avant_engine_destroy(engine);
        println!("avant-capi-smoke: C ABI call succeeded");
    }
    Ok(())
}
