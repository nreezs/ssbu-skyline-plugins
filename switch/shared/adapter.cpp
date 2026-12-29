// The hook table of hook.h (OpenSmash's native mods) on Skyline, so one source makes both the PC mod and the Switch plugin.
// Each hooked function gets an entry that saves every register a call can use in a Ctx, runs the replacement and puts the
// results back. The address a call came from (c->x[30]) is given as in the game's file (0x71...), wherever the game is loaded.
#include "windows.h"
#include "hook.h"

extern "C" { void A64HookFunction(void *symbol, void *replace, void **result); int sky_memcpy(const void *to, const void *from, size_t n); void sk_log(const char *text); }
extern "C" void sk_call(Ctx *c, uint64_t fn);
extern "C" __attribute__((visibility("hidden"))) void *const sk_entries[];
enum { SLOTS = 24 };
static struct { HookFn fn; void *user; void *original; volatile int on; } slots[SLOTS];
static int used;
static const char *why = "";

enum : uint32_t { NOP = 0xD503201F, LDR_X17 = 0x58000051, BR_X17 = 0xD61F0220 };
struct Expected { uint32_t at; uint32_t code[2]; };
static const Expected EXPECTED[] = {
#include "expected.inc"
};
static uint64_t real(uint64_t a) { return a >= 0x7100000000ull && a < 0x7110000000ull ? sk_game(a) : a; }
static uint64_t in_file(uint64_t a) {
    uint64_t base = sk_game(0x7100000000ull);
    return a >= base && a < base + 0x10000000ull ? a - base + 0x7100000000ull : a;
}

template <int I> static void original(Ctx *c) { sk_call(c, (uint64_t)slots[I].original); }
template <int I> struct Fill { static void go(HookOrig *t) { t[I] = original<I>; Fill<I - 1>::go(t); } };
template <> struct Fill<-1> { static void go(HookOrig *) {} };
static HookOrig originals[SLOTS];

// Two plugins on one function: the inner one is called by the other's sk_call, which leaves the address the game called from
// on its stack, behind a mark. Read only when the call did not come from the game itself.
static const uint64_t MARK = 0x536B43616C6C2101ull;   // (the same number is in sk_call)
extern "C" void sk_dispatch(Ctx *c, uint64_t i) {
    uint64_t from = in_file(c->x[30]);
    if (from == c->x[30]) { const uint64_t *f = (const uint64_t *)(c->x[31] + 128); if (f[3] == MARK) from = f[4]; }
    c->x[30] = from;
    if (slots[i].on && slots[i].fn) slots[i].fn(c, slots[i].user);
    else originals[i](c);
}

static int install(uint64_t address, HookFn fn, void *user, HookOrig *orig) {
    if (used == SLOTS) { why = "no slot left"; return 0; }
    int i = used++;
    slots[i].user = user;
    if (orig) *orig = originals[i];
    // Taken by another plugin already: its jump is LDR X17, #8 / BR X17 / the address. Copying those as if they were the
    // function's own instructions can go wrong (the address may look like one), so the address is changed instead.
    uint64_t at = real(address);
    const uint32_t *w = (const uint32_t *)at;
    if (*w == NOP) w++;
    if (w[0] == LDR_X17 && w[1] == BR_X17) {
        uint64_t mine = (uint64_t)sk_entries[i];
        memcpy(&slots[i].original, w + 2, 8);
        slots[i].fn = fn;
        slots[i].on = 1;
        sky_memcpy(w + 2, &mine, 8);
        return i + 1;
    }
    A64HookFunction((void *)at, sk_entries[i], &slots[i].original);
    if (!slots[i].original) { why = "Skyline did not take the hook"; return 0; }
    slots[i].fn = fn;
    slots[i].on = 1;
    return i + 1;
}
static int install_name(const char *, HookFn, void *, HookOrig *) { why = "by name: not on Skyline"; return 0; }
static int remove_(int id) { if (id < 1 || id > used) return 0; slots[id - 1].on = 0; return 1; }
static int enable(int id) { if (id < 1 || id > used) return 0; slots[id - 1].on = 1; return 1; }
static long long calls(int) { return 0; }
static uint64_t address(const char *) { return 0; }
static void call(Ctx *c, uint64_t a) { sk_call(c, real(a)); }
static const char *error() { return why; }

extern "C" void mod_init(const HookApi *api);
extern "C" void sk_start(const char *name) {
    static HookApi api;
    char b[160];
    // Another version of the game has other code here. A function another plugin has taken begins with a jump: not counted.
    int bad = 0, all = sizeof EXPECTED / sizeof *EXPECTED;
    for (const Expected &e : EXPECTED) {
        const uint32_t *w = (const uint32_t *)sk_game(0x7100000000ull + e.at);
        if (memcmp(w, e.code, sizeof e.code) && *w >> 26 != 5 && *w != LDR_X17 && *w != NOP) bad++;
    }
    if (bad) {
        snprintf(b, sizeof b, "[%s] OFF: this is not game version 13.0.5 (%d of %d places differ)", name, bad, all);
        sk_log(b);
        return;
    }
    Fill<SLOTS - 1>::go(originals);
    api.size = sizeof api; api.version = 1;
    api.install = install; api.install_name = install_name; api.remove = remove_; api.enable = enable; api.calls = calls;
    api.address = address; api.call = call; api.log = sk_log; api.error = error;
    mod_init(&api);
}

__asm__(R"(
.text
.balign 16
.macro ENTRY n
.type sk_entry_\n, %function
sk_entry_\n:
  mov w17, #\n
  b sk_enter
.size sk_entry_\n, 8
.endm
.irp n, 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23
ENTRY \n
.endr
.type sk_enter, %function
sk_enter:
  sub sp, sp, #0x320
  stp x0, x1, [sp, #0]
  stp x2, x3, [sp, #16]
  stp x4, x5, [sp, #32]
  stp x6, x7, [sp, #48]
  stp x8, x9, [sp, #64]
  stp x10, x11, [sp, #80]
  stp x12, x13, [sp, #96]
  stp x14, x15, [sp, #112]
  stp x16, x17, [sp, #128]
  stp x18, x19, [sp, #144]
  stp x20, x21, [sp, #160]
  stp x22, x23, [sp, #176]
  stp x24, x25, [sp, #192]
  stp x26, x27, [sp, #208]
  stp x28, x29, [sp, #224]
  add x16, sp, #0x320
  stp x30, x16, [sp, #240]
  str x30, [sp, #0x300]
  stp q0, q1, [sp, #256]
  stp q2, q3, [sp, #288]
  stp q4, q5, [sp, #320]
  stp q6, q7, [sp, #352]
  stp q8, q9, [sp, #384]
  stp q10, q11, [sp, #416]
  stp q12, q13, [sp, #448]
  stp q14, q15, [sp, #480]
  mov x0, sp
  mov w1, w17
  bl sk_dispatch
  ldp x0, x1, [sp, #0]
  ldp x2, x3, [sp, #16]
  ldp x4, x5, [sp, #32]
  ldp x6, x7, [sp, #48]
  ldr x8, [sp, #64]
  ldp q0, q1, [sp, #256]
  ldp q2, q3, [sp, #288]
  ldp q4, q5, [sp, #320]
  ldp q6, q7, [sp, #352]
  ldr x30, [sp, #0x300]
  add sp, sp, #0x320
  ret

// sk_call(Ctx *c, fn): fn with the registers of c, and a copy of the caller's stack arguments (128 bytes); results to c
.global sk_call
.type sk_call, %function
sk_call:
  stp x29, x30, [sp, #-48]!
  mov x29, sp
  str x19, [sp, #16]
  mov x19, x0
  mov x17, x1
  movz x9, #0x2101
  movk x9, #0x6C6C, lsl #16
  movk x9, #0x4361, lsl #32
  movk x9, #0x536B, lsl #48
  ldr x10, [x19, #240]
  stp x9, x10, [sp, #24]
  sub sp, sp, #128
  ldr x9, [x19, #248]
  ldp q0, q1, [x9, #0]
  stp q0, q1, [sp, #0]
  ldp q0, q1, [x9, #32]
  stp q0, q1, [sp, #32]
  ldp q0, q1, [x9, #64]
  stp q0, q1, [sp, #64]
  ldp q0, q1, [x9, #96]
  stp q0, q1, [sp, #96]
  ldp q0, q1, [x19, #256]
  ldp q2, q3, [x19, #288]
  ldp q4, q5, [x19, #320]
  ldp q6, q7, [x19, #352]
  ldp x0, x1, [x19, #0]
  ldp x2, x3, [x19, #16]
  ldp x4, x5, [x19, #32]
  ldp x6, x7, [x19, #48]
  ldr x8, [x19, #64]
  blr x17
  stp x0, x1, [x19, #0]
  stp x2, x3, [x19, #16]
  stp x4, x5, [x19, #32]
  stp x6, x7, [x19, #48]
  str x8, [x19, #64]
  stp q0, q1, [x19, #256]
  stp q2, q3, [x19, #288]
  add sp, sp, #128
  ldr x19, [sp, #16]
  str xzr, [sp, #24]
  ldp x29, x30, [sp], #48
  ret

.section .data.rel.ro, "aw"
.balign 8
.global sk_entries
sk_entries:   // (each entry named: OpenSmash finds a plugin's functions by the pointers to them)
.irp n, 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23
  .quad sk_entry_\n
.endr
.text
)");

// ---- the C and Windows names ------------------------------------------------------------------------------------
static int low(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
int _strnicmp(const char *a, const char *b, size_t n) {
    for (; n; n--, a++, b++) { int d = low((uint8_t)*a) - low((uint8_t)*b); if (d || !*a) return d; }
    return 0;
}
int _stricmp(const char *a, const char *b) { return _strnicmp(a, b, ~(size_t)0); }
size_t wcslen(const wchar_t *s) { size_t n = 0; while (s[n]) n++; return n; }
wchar_t *wcscpy(wchar_t *d, const wchar_t *s) { wchar_t *r = d; while ((*d++ = *s++)) {} return r; }
wchar_t *wcscat(wchar_t *d, const wchar_t *s) { wcscpy(d + wcslen(d), s); return d; }
int wcscmp(const wchar_t *a, const wchar_t *b) { while (*a && *a == *b) a++, b++; return (int)*a - (int)*b; }
int swprintf(wchar_t *o, size_t size, const wchar_t *f, ...) {
    va_list v; va_start(v, f);
    size_t n = 0;
    auto put = [&](wchar_t c) { if (n + 1 < size) o[n] = c; n++; };
    for (; *f; f++) {
        if (*f != '%') { put(*f); continue; }
        f++;
        if (*f == 'l') f++;
        if (*f == 's') for (const wchar_t *s = va_arg(v, const wchar_t *); *s; s++) put(*s);
        else if (*f == 'd') { char b[16]; snprintf(b, sizeof b, "%d", va_arg(v, int)); for (char *p = b; *p; p++) put(*p); }
        else if (*f) put(*f); else break;
    }
    va_end(v);
    if (size) o[n < size ? n : size - 1] = 0;
    return n < size ? (int)n : -1;   // (as Windows: -1 when it did not fit)
}
int MultiByteToWideChar(unsigned, DWORD, const char *s, int n, wchar_t *o, int size) {
    const uint8_t *p = (const uint8_t *)s, *e = p + (n < 0 ? strlen(s) + 1 : (size_t)n);
    int k = 0;
    auto put = [&](uint32_t c) { if (size) { if (k >= size) return false; o[k] = (wchar_t)c; } k++; return true; };
    while (p < e) {
        uint32_t c = *p++;
        int more = c < 0x80 ? 0 : c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : -1;
        if (more < 0) c = 0xFFFD;
        else if (more) { c &= 0x3F >> more; for (; more && p < e && (*p & 0xC0) == 0x80; more--) c = c << 6 | (*p++ & 0x3F); if (more) c = 0xFFFD; }
        if (c > 0xFFFF) { c -= 0x10000; if (!put(0xD800 + (c >> 10)) || !put(0xDC00 + (c & 0x3FF))) return 0; }
        else if (!put(c)) return 0;
    }
    return k;
}
int WideCharToMultiByte(unsigned, DWORD, const wchar_t *s, int n, char *o, int size, const char *, int *) {
    const wchar_t *e = s + (n < 0 ? wcslen(s) + 1 : (size_t)n);
    int k = 0;
    auto put = [&](uint32_t c) { if (size) { if (k >= size) return false; o[k] = (char)c; } k++; return true; };
    while (s < e) {
        uint32_t c = (uint16_t)*s++;
        if (c >= 0xD800 && c < 0xDC00 && s < e && (*s & 0xFC00) == 0xDC00) c = 0x10000 + ((c - 0xD800) << 10) + ((uint16_t)*s++ - 0xDC00);
        bool ok = c < 0x80 ? put(c) : c < 0x800 ? put(0xC0 | c >> 6) && put(0x80 | (c & 63))
                : c < 0x10000 ? put(0xE0 | c >> 12) && put(0x80 | (c >> 6 & 63)) && put(0x80 | (c & 63))
                : put(0xF0 | c >> 18) && put(0x80 | (c >> 12 & 63)) && put(0x80 | (c >> 6 & 63)) && put(0x80 | (c & 63));
        if (!ok) return 0;
    }
    return k;
}
struct Path { char s[1024]; Path(const wchar_t *w) { if (!WideCharToMultiByte(CP_UTF8, 0, w, -1, s, sizeof s, 0, 0)) s[0] = 0; } };
int MoveFileExW(const wchar_t *a, const wchar_t *b, DWORD) { return sk_rename(Path(a).s, Path(b).s); }
int CreateDirectoryW(const wchar_t *a, void *) { return sk_make_dir(Path(a).s); }
// the other mods: each plugin's Rust side exports sk_mod_<name>, and what the others may ask for as sk_<name> (lib.rs)
HMODULE GetModuleHandleW(const wchar_t *dll) {
    char n[80] = "sk_mod_";
    int k = 7;
    for (; *dll && *dll != '.' && k < 79; dll++) n[k++] = (char)*dll;
    n[k] = 0;
    return (HMODULE)sk_symbol(n);
}
void *GetProcAddress(HMODULE, const char *name) { char n[80]; snprintf(n, sizeof n, "sk_%s", name); return (void *)sk_symbol(n); }
struct SvcMemory { uint64_t at, size; uint32_t type, attribute, permission, ipc, device, pad; };
size_t VirtualQuery(const void *a, MEMORY_BASIC_INFORMATION *m, size_t) {
    SvcMemory i; memset(&i, 0, sizeof i);
    register void *x0 __asm__("x0") = &i; register uint64_t x1 __asm__("x1") = 0; register const void *x2 __asm__("x2") = a;
    __asm__ volatile("svc #6" : "+r"(x0), "+r"(x1), "+r"(x2) : : "x3", "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "cc", "memory");
    if ((uint32_t)(uint64_t)x0) return 0;
    m->BaseAddress = (void *)i.at; m->RegionSize = i.size;
    m->State = i.type & 0xFF ? MEM_COMMIT : 0; m->Protect = i.permission & 1 ? 0 : PAGE_NOACCESS;
    return sizeof *m;
}
int DeleteFileW(const wchar_t *a) { return sk_delete(Path(a).s); }
int QueryPerformanceCounter(LARGE_INTEGER *t) { t->QuadPart = (long long)sk_nanos(); return 1; }
uint64_t GetTickCount64() { return sk_nanos() / 1000000; }
uint32_t GetTickCount() { return (uint32_t)GetTickCount64(); }
// a lock: -1 held to write, n > 0 held by n readers
void AcquireSRWLockShared(SRWLOCK *l) {
    for (;;) { int v = __atomic_load_n(&l->v, __ATOMIC_RELAXED); if (v >= 0 && __atomic_compare_exchange_n(&l->v, &v, v + 1, false, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return; sk_yield(); }
}
void ReleaseSRWLockShared(SRWLOCK *l) { __atomic_fetch_sub(&l->v, 1, __ATOMIC_RELEASE); }
void AcquireSRWLockExclusive(SRWLOCK *l) {
    for (;;) { int v = 0; if (__atomic_compare_exchange_n(&l->v, &v, -1, false, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return; sk_yield(); }
}
void ReleaseSRWLockExclusive(SRWLOCK *l) { __atomic_store_n(&l->v, 0, __ATOMIC_RELEASE); }
// a file: read whole when opened, written whole when closed
struct SkFile { char *p; size_t n, cap, at; char mode; bool bad; Path path; SkFile(const wchar_t *w) = delete; };
FILE *_wfopen(const wchar_t *w, const wchar_t *mode) {
    char m = (char)mode[0];
    FILE *f = (FILE *)malloc(sizeof(FILE));
    if (!f) return 0;
    memset(f, 0, sizeof *f);
    WideCharToMultiByte(CP_UTF8, 0, w, -1, f->path.s, sizeof f->path.s, 0, 0);
    f->mode = m;
    if (m == 'r' && !(f->p = sk_read_file(f->path.s, &f->n))) { free(f); return 0; }
    return f;
}
size_t fwrite_(const void *p, size_t a, size_t b, FILE *f) {
    size_t k = a * b;
    if (f->mode == 'r' || f->bad) return 0;
    if (f->n + k > f->cap) {
        size_t cap = (f->n + k) * 2 + 4096;
        char *q = (char *)realloc(f->p, cap);
        if (!q) { f->bad = true; return 0; }
        f->p = q; f->cap = cap;
    }
    memcpy(f->p + f->n, p, k);
    f->n += k;
    return b;
}
int fputs_(const char *s, FILE *f) { size_t n = strlen(s); return fwrite_(s, 1, n, f) == n ? 0 : EOF; }
int fputc_(int c, FILE *f) { char b = (char)c; return fwrite_(&b, 1, 1, f) == 1 ? c : EOF; }
int fprintf_(FILE *f, const char *t, ...) {
    va_list v, w; va_start(v, t); va_copy(w, v);
    int n = vsnprintf(0, 0, t, v); va_end(v);
    char *b = n >= 0 ? (char *)malloc((size_t)n + 1) : 0;
    if (!b) { va_end(w); f->bad = true; return -1; }
    vsnprintf(b, (size_t)n + 1, t, w); va_end(w);
    fwrite_(b, 1, (size_t)n, f); free(b);
    return n;
}
size_t fread_(void *p, size_t a, size_t b, FILE *f) {
    size_t k = a * b; if (k > f->n - f->at) k = f->n - f->at;
    memcpy(p, f->p + f->at, k); f->at += k;
    return a ? k / a : 0;
}
char *fgets_(char *o, int size, FILE *f) {
    int k = 0;
    while (k + 1 < size && f->at < f->n) { char c = f->p[f->at++]; o[k++] = c; if (c == '\n') break; }
    if (!k) return 0;
    o[k] = 0;
    return o;
}
int ferror_(FILE *f) { return f->bad; }
int fflush_(FILE *f) { return f->bad ? EOF : 0; }
int fclose_(FILE *f) {
    bool ok = !f->bad && (f->mode == 'r' || sk_write_file(f->path.s, f->p ? f->p : "", f->n, f->mode == 'a'));
    free(f->p); free(f);
    return ok ? 0 : EOF;
}
// a letter without its case and accent: Latin letters up to U+00FF (Pokémon, Señor), and case only for Greek and Cyrillic
static wchar_t plain(wchar_t c) {
    static const char LATIN[] = "aaaaaa_ceeeeiiii_nooooo_ouuuuy__aaaaaa_ceeeeiiii_nooooo_ouuuuy_y";   // U+00C0-U+00FF; _: as it is, in lower case
    if (c < 0x80) return (wchar_t)low(c);
    if (c >= 0xC0 && c <= 0xFF) { char p = LATIN[c - 0xC0]; return p != '_' ? (wchar_t)p : c < 0xDF && c != 0xD7 ? (wchar_t)(c + 32) : c; }
    if ((c >= 0x391 && c <= 0x3A9) || (c >= 0x410 && c <= 0x42F)) return (wchar_t)(c + 32);
    return c;
}
static bool accent(wchar_t c) { return c >= 0x300 && c < 0x370; }
int CompareStringEx(const wchar_t *, DWORD, const wchar_t *a, int, const wchar_t *b, int, void *, void *, intptr_t) {
    for (;; a++, b++) {
        while (accent(*a)) a++;
        while (accent(*b)) b++;
        if (plain(*a) != plain(*b)) return 1;
        if (!*a) return CSTR_EQUAL;
    }
}
