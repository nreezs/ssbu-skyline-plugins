#[path = "../../shared/plugin.rs"] mod plugin;
#[no_mangle] pub extern "C" fn sk_mod_keep_costume() {}   // (the other plugins look for it)
#[skyline::main(name = "keep-costume")]
pub fn main() { plugin::start("keep-costume"); }
