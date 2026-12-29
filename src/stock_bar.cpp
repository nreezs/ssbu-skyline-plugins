// Stock Bar (PC port) - the number of stocks on the character select's title bar, changed there.
//
// Regular Smash with a stock rule: the yellow bar reads "Solo Battle   Stock 3". Point any hand at it: L one stock fewer,
// R one more (held: keeps going), 1 to 99. It changes the rules in use, not the saved ruleset.
// The rules in use: 0x710530A974, + 1 the kind (1: stock), + 6 the stocks (as Stock Squad reads them).
#include "hook.h"
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef SK_SWITCH   // the Skyline plugin (custom-mods/switch): the game is loaded anywhere
#define GAME(a) sk_game(a)
#else
#define GAME(a) (a)
#endif

static const HookApi *api;
static HookOrig o_css, o_pane, o_text, o_chars;
static uint8_t &u8(uint64_t a) { return *(uint8_t *)a; }
static uint32_t &u32(uint64_t a) { return *(uint32_t *)a; }
static uint64_t &u64(uint64_t a) { return *(uint64_t *)a; }
#define RULES GAME(0x710530A974ull)
static const uint64_t SET_TEXT = 0x71037A2270ull, GAME_TEXT = 0x710377A264ull;
enum { PAD_L = 0x1B8, PAD_R = 0x1BC, HANDS = 8 };
static bool in_css, verbose, our_text;
static bool foreign;          // another mod is saying something in the bar: left alone
static uint64_t title;        // the bar's text box
static wchar_t base[128], shown[200];
static int shown_stocks;
static bool shown_pointed;
static ULONGLONG again[HANDS];
static int (*skips)();        // Quick Select: does Smash skip the rules screen (Y on the bar changes it, there)
static int shown_skip;

static void logf_(const char *f, ...) {
    char b[300];
    va_list v;
    va_start(v, f);
    vsnprintf(b, sizeof b, f, v);
    va_end(v);
    api->log(b);
}
static void write(Ctx *c, const wchar_t *t) {
    uint64_t keep[32];
    memcpy(keep, c->x, sizeof keep);
    c->x[0] = title;
    c->x[1] = (uint64_t)t;
    c->x[2] = wcslen(t);
    our_text = true;
    api->call(c, SET_TEXT);
    our_text = false;
    memcpy(c->x, keep, sizeof keep);
}
static void pane_(Ctx *c, void *) {   // the title bar is made
    uint64_t out = c->x[8], from = c->x[30];
    o_pane(c);
    if (from != 0x7101A24528ull) return;
    uint64_t p = u64(out + 8);
    title = p ? u64(p + 0x10) : 0;
    base[0] = shown[0] = 0;
    foreign = false;
}
static void text_(Ctx *c, void *) {
    if (title && in_css && !our_text && c->x[0] == title && c->x[1]) {
        wchar_t t[128];
        size_t n = (uint32_t)c->x[2];
        if (n > 127) n = 127;
        memcpy(t, (void *)c->x[1], 2 * n);
        t[n] = 0;
        if (c->x[30] == GAME_TEXT) { wcscpy(base, t); foreign = false; shown[0] = 0; }
        else if (!wcscmp(t, base) || !wcscmp(t, shown)) { foreign = false; shown[0] = 0; }   // it put the bar back
        else foreign = true;
    }
    o_text(c);
}
static bool pointing(uint64_t hand) {   // the bar: x 342 to 972, y 0 to 80 of 1920 x 1080 (from the middle, y up)
    uint64_t body = u64(hand + 0x20), place = body ? u64(body + 0x100) : 0;
    if (!place) return false;
    float x = *(float *)(place + 0x60), y = *(float *)(place + 0x64);
    return x > -620 && x < 15 && y > 455;
}
static void css_(Ctx *c, void *) {
    uint64_t s = c->x[0], pads[HANDS];
    uint32_t l[HANDS], r[HANDS];
    int n = 0;
    bool pointed = false;
    if (in_css && title && !foreign && u8(RULES + 1) == 1) {
        uint64_t b = u64(s + 0x238), e = u64(s + 0x240);
        for (int i = 0; b != e && i < HANDS; b += 0x10, i++) {
            uint64_t h = u64(b + 8), pad = h ? u64(h + 0x10) : 0;
            if (pad) pad = u64(pad + 8);
            if (!pad || !u8(h + 0x36) || !pointing(h)) continue;
            pointed = true;
            pads[n] = pad; l[n] = u32(pad + PAD_L); r[n] = u32(pad + PAD_R);
            bool less = l[n] != 0, more = r[n] != 0;
            ULONGLONG now = GetTickCount64();
            if (less == more) again[i] = 0;
            else if (!again[i] || now >= again[i]) {
                again[i] = now + (again[i] ? 90 : 450);
                int k = u8(RULES + 6) + (more ? 1 : -1);
                if (k >= 1 && k <= 99) { u8(RULES + 6) = (uint8_t)k; if (verbose) logf_("[stock-bar] %d stocks", k); }
            }
            u32(pad + PAD_L) = u32(pad + PAD_R) = 0;
            n++;
        }
    }
    o_css(c);
    for (int i = 0; i < n; i++) { u32(pads[i] + PAD_L) = l[i]; u32(pads[i] + PAD_R) = r[i]; }
    if (!in_css || !title || foreign || !base[0] || u8(RULES + 1) != 1) return;
    int k = u8(RULES + 6);
    static bool looked;
    if (!looked) {
        looked = true;
        HMODULE q = GetModuleHandleW(L"quick_select.dll");
        if (q) skips = (int (*)())GetProcAddress(q, "quick_select_skips");
    }
    int sk = skips ? skips() : 0;
    if (shown[0] && k == shown_stocks && pointed == shown_pointed && sk == shown_skip) return;
    if (pointed && skips) swprintf(shown, 200, L"L/R: Stock %d   Y: Skip rules %ls", k, sk ? L"on" : L"off");
    else if (pointed) swprintf(shown, 200, L"L: Fewer  R: More    Stock %d", k);
    else swprintf(shown, 200, L"%ls    Stock %d", base, k);
    shown_stocks = k;
    shown_skip = sk;
    shown_pointed = pointed;
    write(c, shown);
}
static void chars_(Ctx *c, void *) {   // step "characters" of regular Smash
    uint64_t seq = c->x[0];
    uint32_t d = u32(seq + 0x11C);
    if (u32(seq + 0x124) == 0) {
        in_css = true;
        memset(again, 0, sizeof again);
        if (verbose) logf_("[stock-bar] character select: rule %d, %d stocks", u8(RULES + 1), u8(RULES + 6));
    }
    o_chars(c);
    if (d < 0x13 && u32(seq + 0xD0 + 4ull * d) != 5) { in_css = false; title = 0; }
}
extern "C" MOD_EXPORT void mod_init(const HookApi *a) {
    api = a;
    const char *f = getenv("STOCK_BAR_LOG");
    verbose = f && *f && *f != '0';
    struct { uint64_t at; HookFn fn; HookOrig *orig; } h[] = {
        {0x7101A2B570ull, css_, &o_css}, {0x7103776910ull, pane_, &o_pane}, {SET_TEXT, text_, &o_text}, {0x71023353A0ull, chars_, &o_chars} };
    int ids[4];
    bool ok = true;
    for (int i = 0; i < 4; i++) ok &= (ids[i] = api->install(h[i].at, h[i].fn, 0, h[i].orig)) != 0;
    if (ok) { api->log("[stock-bar] ready"); return; }
    for (int id : ids) if (id) api->remove(id);
    api->log("[stock-bar] OFF: the game did not take the hooks");
}
