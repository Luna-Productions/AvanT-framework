use std::env;

fn main() {
    if let Ok(dir) = env::var("AVANT_CAPI_LIB_DIR") {
        println!("cargo:rustc-link-search=native={dir}");
        if cfg!(target_family = "unix") {
            println!("cargo:rustc-link-arg=-Wl,-rpath,{dir}");
        }
    }
    println!("cargo:rustc-link-lib=dylib=avant");
}
