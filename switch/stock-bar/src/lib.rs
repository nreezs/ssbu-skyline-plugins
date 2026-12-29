#[path = "../../shared/plugin.rs"] mod plugin;
#[no_mangle] pub extern "C" fn sk_mod_stock_bar() {}   // (the other plugins look for it)
#[skyline::main(name = "stock-bar")]
pub fn main() { plugin::start("stock-bar"); }
