#[path = "../../shared/plugin.rs"] mod plugin;
#[no_mangle] pub extern "C" fn sk_mod_voice_language() {}   // (the other plugins look for it)
#[skyline::main(name = "voice-language")]
pub fn main() { plugin::start("voice-language"); }
