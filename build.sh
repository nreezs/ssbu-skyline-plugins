#!/bin/sh
# Builds custom-mods/src/*.cpp into custom-mods/build/dll/<name>.dll with the compiler OpenSmash brings.
# Run in Git Bash from the OpenSmash folder:  sh custom-mods/build.sh
set -e
W() { cygpath -w "$(realpath "$1")"; }
V=$(ls -d deps/msvc/VC/Tools/MSVC/* | tail -1)
KI=$(ls -d "deps/msvc/Windows Kits/10/Include/"* | tail -1)
KL=$(ls -d "deps/msvc/Windows Kits/10/Lib/"* | tail -1)
mkdir -p custom-mods/build/obj custom-mods/build/dll
OBJ=$(W custom-mods/build/obj); DLL=$(W custom-mods/build/dll)
export MSYS_NO_PATHCONV=1 MSYS2_ARG_CONV_EXCL='*'
for s in custom-mods/src/*.cpp; do
  n=$(basename "$s" .cpp)
  ./deps/llvm/bin/clang-cl.exe /nologo /std:c++17 /O2 /EHsc /MT /W3 -Wno-ignored-attributes -Wno-ignored-pragma-intrinsic -Wno-nonportable-include-path -Wno-pragma-pack /D_CRT_SECURE_NO_WARNINGS \
    "/I$(W ssbu-recomp/fighter_sdk/include)" "/I$(W "$V/include")" "/I$(W "$KI/ucrt")" "/I$(W "$KI/um")" "/I$(W "$KI/shared")" \
    "/Fo$OBJ\\$n.obj" /c "$(W "$s")"
  ./deps/llvm/bin/lld-link.exe /nologo /dll "/out:$DLL\\$n.dll" "/implib:$OBJ\\$n.lib" \
    "/libpath:$(W "$V/lib/x64")" "/libpath:$(W "$KL/um/x64")" "/libpath:$(W "$KL/ucrt/x64")" "$OBJ\\$n.obj"
  echo "built custom-mods/build/dll/$n.dll"
done
