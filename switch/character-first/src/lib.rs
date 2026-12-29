#[path = "../../shared/plugin.rs"] mod plugin;
#[no_mangle] pub extern "C" fn sk_mod_character_first() {}   // (the other plugins look for it)
#[skyline::main(name = "character-first")]
pub fn main() { plugin::start("character-first"); }
