#!/bin/sh
# The Switch plugins of the PC mods: sh custom-mods/switch/build.sh   (Git Bash, from the OpenSmash folder)
# Result: custom-mods/switch/out/<mod>/plugin.nro   Needs deps/rust (Rust nightly, cargo-skyline) and deps/llvm.
set -e
O=$(pwd); W="$O/custom-mods/switch"; B=${SK_BUILD:-$W/target}; w() { cygpath -m "$1"; }
CL="$O/deps/llvm/bin/clang-cl.exe"
F="--driver-mode=g++ --target=aarch64-none-elf -std=c++17 -O2 -fPIC -ffreestanding -fno-builtin-printf -nostdinc -fshort-wchar -fno-exceptions -fno-rtti -fno-threadsafe-statics -fno-stack-protector -mno-outline-atomics -fvisibility=hidden -DSK_SWITCH -Wno-ignored-attributes"
one() {   # <folder> <source> <crate>
  mkdir -p "$B/obj/$1" "$W/out/$1"
  PYTHONUTF8=1 "$O/deps/venv/Scripts/python.exe" "$W/shared/expected.py" "custom-mods/src/$2.cpp" "$(w "$B/obj/$1/expected.inc")"
  "$CL" $F "-I$(w "$B/obj/$1")" "-I$(w "$W/shared/include")" "-I$(w "$O/ssbu-recomp/fighter_sdk/include")" -c "$(w "$O/custom-mods/src/$2.cpp")" -o "$(w "$B/obj/$1/mod.o")"
  "$CL" $F "-I$(w "$B/obj/$1")" "-I$(w "$W/shared/include")" "-I$(w "$O/ssbu-recomp/fighter_sdk/include")" -c "$(w "$W/shared/adapter.cpp")" -o "$(w "$B/obj/$1/adapter.o")"
  (cd "$W/$1" && touch build.rs && SK_OBJ="$(w "$B/obj/$1")" CARGO_TARGET_DIR="$(w "$B/$1")" cargo skyline build --release 2>&1 | grep -E "^(error|warning: unused)|rust-lld|undefined|-->" || true)
  cp "$B/$1/aarch64-skyline-switch/release/lib$3.nro" "$W/out/$1/plugin.nro" && echo "built custom-mods/switch/out/$1/plugin.nro"
}
for m in ${*:-character-first random-plus quick-select keep-costume stock-bar voice-language}; do u=$(echo $m | tr - _); one $m $u $u; done
