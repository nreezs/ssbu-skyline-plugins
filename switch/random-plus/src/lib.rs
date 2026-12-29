#[path = "../../shared/plugin.rs"] mod plugin;
#[no_mangle] pub extern "C" fn sk_mod_random_plus() {}
extern "C" { fn random_plus_menu_open() -> bool; }
#[no_mangle] pub unsafe extern "C" fn sk_random_plus_menu_open() -> bool { random_plus_menu_open() }   // (Voice Language asks)
// The files a player can edit, made on the first start in sd:/ultimate/random_plus/.
const FILES: [(&str, &str); 3] = [("random_plus.ini", include_str!("../defaults/random_plus.ini")),
    ("random_groups.txt", include_str!("../defaults/random_groups.txt")), ("random_stage_groups.txt", include_str!("../defaults/random_stage_groups.txt"))];
#[skyline::main(name = "random-plus")]
pub fn main() {
    let dir = "sd:/ultimate/random_plus/";
    let _ = std::fs::create_dir_all(dir);
    for (n, t) in FILES { let p = format!("{dir}{n}"); if !std::path::Path::new(&p).is_file() { let _ = std::fs::write(&p, t); } }
    plugin::start("random-plus");
}
