// The Rust side of a Skyline plugin made from one of the PC mods: files, time and the game's address for ../adapter.cpp.
use std::ffi::{c_char, c_void, CStr};
use std::io::Write;

extern "C" { fn malloc(n: usize) -> *mut c_void; fn sk_start(name: *const c_char); }
unsafe fn text<'a>(p: *const c_char) -> std::borrow::Cow<'a, str> { CStr::from_ptr(p).to_string_lossy() }

#[no_mangle] pub unsafe extern "C" fn sk_log(p: *const c_char) { println!("{}", text(p)); }
#[no_mangle] pub unsafe extern "C" fn sk_game(at: u64) -> u64 {
    skyline::hooks::getRegionAddress(skyline::hooks::Region::Text) as u64 + (at - 0x7100000000)
}
#[no_mangle] pub unsafe extern "C" fn sk_symbol(name: *const c_char) -> u64 {
    let mut at = 0usize;
    if skyline::nn::ro::LookupSymbol(&mut at as *mut usize as _, name as _) == 0 { at as u64 } else { 0 }
}
#[no_mangle] pub unsafe extern "C" fn sk_nanos() -> u64 {
    static START: std::sync::OnceLock<std::time::Instant> = std::sync::OnceLock::new();
    START.get_or_init(std::time::Instant::now).elapsed().as_nanos() as u64 + 1
}
#[no_mangle] pub unsafe extern "C" fn sk_yield() { std::thread::yield_now(); }
#[no_mangle] pub unsafe extern "C" fn sk_read_file(path: *const c_char, n: *mut usize) -> *mut u8 {
    let Ok(b) = std::fs::read(&*text(path)) else { return std::ptr::null_mut() };
    let p = malloc(b.len() + 1) as *mut u8;
    if p.is_null() { return p; }
    std::ptr::copy_nonoverlapping(b.as_ptr(), p, b.len());
    *p.add(b.len()) = 0;
    *n = b.len();
    p
}
#[no_mangle] pub unsafe extern "C" fn sk_write_file(path: *const c_char, p: *const u8, n: usize, append: i32) -> i32 {
    let (path, new) = (text(path), std::slice::from_raw_parts(p, n));
    let mut all = if append != 0 { std::fs::read(&*path).unwrap_or_default() } else { Vec::new() };
    all.extend_from_slice(new);
    std::fs::File::create(&*path).and_then(|mut f| { f.write_all(&all)?; f.flush() }).is_ok() as i32
}
#[no_mangle] pub unsafe extern "C" fn sk_rename(a: *const c_char, b: *const c_char) -> i32 {
    // (the Switch does not rename over a file that is there: the old one is put aside until the new one is in place)
    let (a, b) = (text(a), text(b));
    let old = format!("{b}.old");
    let _ = std::fs::remove_file(&old);
    let had = std::fs::rename(&*b, &old).is_ok();
    let ok = std::fs::rename(&*a, &*b).is_ok();
    if had { if ok { let _ = std::fs::remove_file(&old); } else { let _ = std::fs::rename(&old, &*b); } }
    ok as i32
}
#[no_mangle] pub unsafe extern "C" fn sk_delete(a: *const c_char) -> i32 { std::fs::remove_file(&*text(a)).is_ok() as i32 }
#[no_mangle] pub unsafe extern "C" fn sk_make_dir(a: *const c_char) -> i32 { let p = text(a); (std::fs::create_dir_all(&*p).is_ok() || std::path::Path::new(&*p).is_dir()) as i32 }
#[no_mangle] pub unsafe extern "C" fn sk_exists(a: *const c_char) -> i32 { std::path::Path::new(&*text(a)).is_file() as i32 }

pub fn start(name: &str) { let n = std::ffi::CString::new(name).unwrap(); unsafe { sk_start(n.as_ptr()) } }
