#[path = "../../shared/plugin.rs"] mod plugin;
#[no_mangle] pub extern "C" fn sk_mod_quick_select() {}   // (the other plugins look for it)
extern "C" { fn quick_select_skips() -> i32; }
#[no_mangle] pub unsafe extern "C" fn sk_quick_select_skips() -> i32 { quick_select_skips() }   // (Stock Bar asks)
#[skyline::main(name = "quick-select")]
pub fn main() { plugin::start("quick-select"); }
