use std::path::PathBuf;

fn main() {
    let manifest = PathBuf::from(
        std::env::var_os("CARGO_MANIFEST_DIR").expect("Cargo supplies CARGO_MANIFEST_DIR"),
    );
    let mut include = vec![manifest.join("core"), manifest.join("ml")];
    if let Some(extra) = std::env::var_os("DEP_PLANTBENCH_INCLUDE") {
        include.push(PathBuf::from(extra));
    }
    let mut core = cc::Build::new();
    core.file("core/tagtwins_core.c")
        .opt_level(2)
        .warnings(true)
        .extra_warnings(true)
        .flag_if_supported("-std=c99");
    for dir in &include {
        core.include(dir);
    }
    let mut ml = cc::Build::new();
    ml.cpp(true)
        .file("ml/tagtwins_ml.cpp")
        .opt_level(2)
        .warnings(true)
        .extra_warnings(true)
        .std("c++17");
    for dir in &include {
        ml.include(dir);
    }
    ml.compile("tagtwins_ml");
    core.compile("tagtwins_core");
    for path in [
        "core/tagtwins_core.c",
        "core/tagtwins_core.h",
        "ml/tagtwins_ml.cpp",
        "ml/tagtwins_ml.h",
    ] {
        println!("cargo:rerun-if-changed={path}");
    }
}
