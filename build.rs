fn main() {
    let out = std::path::PathBuf::from(std::env::var_os("OUT_DIR").unwrap());
    println!("cargo:rerun-if-changed=windows");
    cc::Build::new()
        .flag_if_supported("/utf-8")
        .file("windows/tray.c")
        .compile("tray");
    let msvc = std::env::var("CARGO_CFG_TARGET_ENV").unwrap() == "msvc";
    let resource = out.join(if msvc { "tray.res" } else { "tray.o" });
    let mut cmd = std::process::Command::new(if msvc { "rc" } else { "windres" });
    cmd.current_dir("windows");
    if msvc {
        cmd.arg("/fo").arg(&resource).arg("tray.rc");
    } else {
        cmd.args(["-i", "tray.rc", "-O", "coff", "-o"])
            .arg(&resource);
    }
    assert!(cmd.status().unwrap().success());
    println!("cargo:rustc-link-arg={}", resource.display());
    for lib in [
        "user32", "shell32", "advapi32", "gdi32", "dwmapi", "comctl32",
    ] {
        println!("cargo:rustc-link-lib={lib}");
    }
}
