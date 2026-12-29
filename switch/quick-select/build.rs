fn main() {
    for o in ["mod.o", "adapter.o"] { println!("cargo:rustc-link-arg={}/{o}", std::env::var("SK_OBJ").expect("run ../build.sh")); }
    println!("cargo:rerun-if-env-changed=SK_OBJ");
    println!("cargo:rerun-if-changed={}", std::env::var("SK_OBJ").unwrap());
}
