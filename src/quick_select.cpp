// Quick Select (PC port) - a faster cursor on the character select, and regular Smash without its rules screen.
//
// Settings: config/quick_select/quick_select.ini (made at the first start).
//   Cursor: each frame the game moves a cursor by up to 21 units; the mod adds a share of that step, inside the game's own
//   limits (+ 0x90 of the thing that places it: least x, most x, least y, most y). A jump (a cursor put back) is left alone.
//   Rules screen: regular Smash is a list of numbered steps (see character_first.cpp). When the list begins at the rules, the
//   mod writes the rules itself and names the next step, so the screen never opens. Back from the characters still opens it.
//   On the character select, point at the bar at the top and press Y to have the rules screen again, or not (Stock Bar says so).
#include "hook.h"
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef SK_SWITCH   // the Skyline plugin (custom-mods/switch): the game is loaded anywhere
#define GAME(a) sk_game(a)
#else
#define GAME(a) (a)
#endif

static const HookApi *api;
static HookOrig o_css, o_rules, o_chars;
static uint8_t &u8(uint64_t a) { return *(uint8_t *)a; }
static uint32_t &u32(uint64_t a) { return *(uint32_t *)a; }
static uint64_t &u64(uint64_t a) { return *(uint64_t *)a; }
enum { RULES = 2, STAGE = 4, CHARS = 5, MAX_DEPTH = 0x13, HANDS = 8, PAD_Y = 0x1B4 };

static float cursor = 1.3f;
static int skip = 1, stocks = 3, minutes = 10;
static bool in_css;
static wchar_t ini[MAX_PATH + 60];

static void save() {
    FILE *f = ini[0] ? _wfopen(ini, L"wb") : 0;
    if (!f) return;
    fprintf(f, "; Quick Select\n"
               "; cursor: how fast the cursor moves on the character select. 1 = the game's own speed, up to 2.\n"
               "; skip_rules: on = Smash opens the character select at once, with the stocks and minutes below and no items.\n"
               ";   (Back from the character select still opens the rules. Also changed there: point at the top bar, press Y.)\n"
               "cursor = %.2f\nskip_rules = %s\nstocks = %d\nminutes = %d\n", cursor, skip ? "on" : "off", stocks, minutes);
    fclose(f);
}
static void load() {
#ifdef SK_SWITCH
    wcscpy(ini, L"sd:/ultimate/quick_select");
    CreateDirectoryW(ini, 0);
    wcscat(ini, L"/quick_select.ini");
#else
    DWORD n = GetEnvironmentVariableW(L"QUICK_SELECT_DIR", ini, MAX_PATH);   // (tests)
    if (!n || n >= MAX_PATH) {
        HMODULE me = 0;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&load, &me);
        n = GetModuleFileNameW(me, ini, MAX_PATH);
        for (int up = 0; up < 4 && n && n < MAX_PATH; up++) {   // mods/<this>/native/quick_select.dll
            wchar_t *s = wcsrchr(ini, L'\\');
            if (!s) { n = 0; break; }
            *s = 0;
        }
        if (!n || n >= MAX_PATH || wcslen(ini) > MAX_PATH - 40) ini[0] = 0;
        else {
            wcscat(ini, L"\\config");
            DWORD a = GetFileAttributesW(ini);
            if (a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_DIRECTORY)) ini[0] = 0;
            else wcscat(ini, L"\\quick_select");
        }
    }
    if (ini[0]) { CreateDirectoryW(ini, 0); wcscat(ini, L"\\quick_select.ini"); }
#endif
    FILE *f = ini[0] ? _wfopen(ini, L"rb") : 0;
    if (!f) { save(); return; }
    char line[200], key[40], v[40];
    while (fgets(line, sizeof line, f)) {
        if (line[0] == ';' || sscanf(line, " %31[a-z_] = %31s", key, v) != 2) continue;
        if (!strcmp(key, "cursor")) { float x = (float)atof(v); if (x >= 0.5f && x <= 2.0f) cursor = x; }
        else if (!strcmp(key, "skip_rules")) skip = !_stricmp(v, "on") || !strcmp(v, "1") || !_stricmp(v, "yes");
        else if (!strcmp(key, "stocks")) { int x = atoi(v); if (x >= 1 && x <= 99) stocks = x; }
        else if (!strcmp(key, "minutes")) { int x = atoi(v); if (x >= 1 && x <= 99) minutes = x; }
    }
    fclose(f);
}

// The rules in use, 0x710530A96C on, as the rules screen leaves them for a saved ruleset with stocks, a time limit and no items.
// + 0xC the seconds (16 bits), + 0xE the stocks. From + 0x43 on: the stages Random may pick (all of them).
#define BLOCK GAME(0x710530A96Cull)
static const uint8_t BASE[0x50] = {
    0, 0, 0, 0,  0, 0, 0, 0,  0, 1, 0, 0,  0x58, 2, 3, 5,  0, 0, 2, 0,  0, 0, 0xA, 0,  0, 0, 1, 0,  0, 1, 0, 1,
    0, 0, 0, 0,  1, 0, 0, 0,  0, 0, 0, 0xFF,  0, 0, 0, 0,  0, 0, 0, 0,  0, 0, 0, 0,  0, 0, 0, 0,  0, 0, 0, 0,
    0, 0, 0xFC, 0xFF,  0xFF, 0xFF, 0xFF, 0xFF,  0xFF, 0xFF, 0xFF, 0xFF,  0xFF, 0xFF, 0xFF, 0xFF };
static void rules_(Ctx *c, void *) {
    uint64_t seq = c->x[0];
    uint32_t d = u32(seq + 0x11C);
    if (!skip || d >= MAX_DEPTH || u32(seq + 0x124) != 0 || u32(seq + 0x128) != 0) { o_rules(c); return; }   // (0x128: the step before)
    memcpy((void *)BLOCK, BASE, sizeof BASE);
    *(uint16_t *)(BLOCK + 0xC) = (uint16_t)(minutes * 60);
    u8(BLOCK + 0xE) = (uint8_t)stocks;
    u32(seq + 0xD0 + 4ull * d) = GetModuleHandleW(L"character_first.dll") ? CHARS : STAGE;
    char m[80];
    snprintf(m, sizeof m, "[quick-select] rules screen skipped: %d stocks, %d minutes", stocks, minutes);
    api->log(m);
}
static void chars_(Ctx *c, void *) {
    uint64_t seq = c->x[0];
    uint32_t d = u32(seq + 0x11C);
    if (u32(seq + 0x124) == 0) in_css = true;
    o_chars(c);
    if (d < MAX_DEPTH && u32(seq + 0xD0 + 4ull * d) != CHARS) in_css = false;
}
static struct Last { uint64_t p; float x, y; } last[HANDS];
static void css_(Ctx *c, void *) {   // each frame of any character select, before the game reads the pads
    uint64_t s = c->x[0], b = u64(s + 0x238), e = u64(s + 0x240), pads[HANDS];
    uint32_t y[HANDS];
    int n = 0;
    for (int i = 0; b != e && i < HANDS; b += 0x10, i++) {
        uint64_t h = u64(b + 8), body = h ? u64(h + 0x20) : 0, p = body ? u64(body + 0x100) : 0;
        if (!p) continue;
        float px = *(float *)(p + 0x60), py = *(float *)(p + 0x64);
        uint64_t pad = u64(h + 0x10);
        if (pad) pad = u64(pad + 8);
        if (!in_css || !pad || !u8(h + 0x36) || px <= -620 || px >= 15 || py <= 455 || !u32(pad + PAD_Y)) continue;   // (the bar)
        if (u32(pad + PAD_Y) & 2) { skip = !skip; save(); api->log(skip ? "[quick-select] rules screen: skipped" : "[quick-select] rules screen: shown"); }
        pads[n] = pad;
        y[n++] = u32(pad + PAD_Y);
        u32(pad + PAD_Y) = 0;
    }
    o_css(c);
    for (int i = 0; i < n; i++) u32(pads[i] + PAD_Y) = y[i];
    b = u64(s + 0x238);
    e = u64(s + 0x240);
    for (int i = 0; b != e && i < HANDS; b += 0x10, i++) {
        uint64_t h = u64(b + 8), body = h ? u64(h + 0x20) : 0, p = body ? u64(body + 0x100) : 0;
        Last &l = last[i];
        if (!p) { l.p = 0; continue; }
        float *at = (float *)(p + 0x60);
        const float *lim = (const float *)(p + 0x90);
        if (l.p == p && u8(h + 0x36) && cursor != 1.0f) {
            float d[2] = { at[0] - l.x, at[1] - l.y };
            if ((d[0] || d[1]) && d[0] * d[0] + d[1] * d[1] < 31.0f * 31.0f) {
                for (int k = 0; k < 2; k++) {
                    float v = at[k] + d[k] * (cursor - 1.0f);
                    if (v < lim[2 * k]) v = lim[2 * k];
                    if (v > lim[2 * k + 1]) v = lim[2 * k + 1];
                    at[k] = *(float *)(p + 0x70 + 4 * k) = v;
                }
                uint64_t pane = u64(p + 0x38);   // (as the game's own "put a cursor there", 0x7101A31430)
                if (pane) { *(float *)(pane + 0x30) = at[0]; *(float *)(pane + 0x34) = at[1]; u8(pane + 0x58) |= 0x10; }
            }
        }
        l.p = p; l.x = at[0]; l.y = at[1];
    }
}
extern "C" MOD_EXPORT int quick_select_skips() { return skip; }   // (Stock Bar says it in the bar)
extern "C" MOD_EXPORT void mod_init(const HookApi *a) {
    api = a;
    load();
    struct { uint64_t at; HookFn fn; HookOrig *orig; } h[] = {
        {0x7101A2B570ull, css_, &o_css}, {0x7102334830ull, rules_, &o_rules}, {0x71023353A0ull, chars_, &o_chars} };
    int ids[3];
    bool ok = true;
    for (int i = 0; i < 3; i++) ok &= (ids[i] = api->install(h[i].at, h[i].fn, 0, h[i].orig)) != 0;
    if (ok) { api->log("[quick-select] ready"); return; }
    for (int id : ids) if (id) api->remove(id);
    api->log("[quick-select] OFF: the game did not take the hooks");
}
