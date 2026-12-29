# expected.py <mod.cpp> <out.inc>: the first 8 bytes the game (13.0.5, dump/exefs/main) has at each function the mod names.
import re, struct, sys
sys.path.insert(0, "tools")
import nso
d = open("dump/exefs/main", "rb").read()
off, mem, size = struct.unpack_from("<3I", d, 0x10); comp = struct.unpack_from("<I", d, 0x60)[0]
flags = struct.unpack_from("<I", d, 0xC)[0]
text = nso.lz4_block(d[off:off + comp], size) if flags & 1 else d[off:off + size]
src = re.sub(r"//.*", "", open(sys.argv[1], encoding="utf-8").read())
at = sorted({int(a, 16) - 0x7100000000 for a in re.findall(r"(?:install|call)\([^;]*?(0x71[0-9A-Fa-f]{8})", src) + re.findall(r"\{(0x71[0-9A-Fa-f]{8})ull, \w+_,", src)})
at = [a for a in at if a % 4 == 0 and a < size]
open(sys.argv[2], "w").write("".join("    {0x%x, {0x%08x, 0x%08x}},\n" % ((a,) + struct.unpack_from("<2I", text, a)) for a in at))
print(sys.argv[1], len(at), "places")
