// Voice Language (PC port) - the battle voice of every fighter with more than one recording, changed on the character select.
//
// Hold a token over one of those fighters: the title bar says their language, Y goes to the next one. Saved in
// config/voice_language/voice_language.ini. Marth and Roy begin in Japanese, everyone else in the game's own language.
//
// Both recordings are in everyone's game. A voice bank (sound/bank/fighter_voice/vc_marth_c00.nus3audio and .nus3bank) is a
// regional file: its info has one {folder, data} entry per language, and the game reads the one of its own language each time
// it loads the file (these files are read one by one, not with a fighter's folder). So Japanese = every language's entry
// holds what the Japanese one does. Nothing is added to the game's files, and what a match computes does not depend on it.
// Costumes that share the bank share the language; a mod's fighter with a voice of its own keeps that.
//
// The game's tables: [0x7105332F20] the file system, + 0x78 -> {arc}; arc + 0x38 header (+ 4: number of paths), + 0x60 paths
// (32 bytes: hash | index << 40), + 0x68 indices (8: ., info), + 0x90 infos (16: ., ., first entry, flags), + 0x98 entries (12).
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
static HookOrig o_css, o_pane, o_text, o_files;
static uint8_t &u8(uint64_t a) { return *(uint8_t *)a; }
static uint32_t &u32(uint64_t a) { return *(uint32_t *)a; }
static uint64_t &u64(uint64_t a) { return *(uint64_t *)a; }
#define FILES GAME(0x7105332F20ull)
static const uint64_t SET_TEXT = 0x71037A2270ull, TILE = 0xB0;
static const uint64_t GAME_TEXT = 0x710377A264ull;   // where the game's own title writes return to
static const uint32_t REGIONAL = 0x8000;
enum { PAD_Y = 0x1B4, HANDS = 8, MOST = 64, LANGS = 14, BANKS = 24, VOICES = 4 };
static bool verbose;

// The languages: the code in the settings, the name, and whose entry of the 14 (jp_ja us_en us_fr us_es eu_en eu_fr eu_es eu_de
// eu_nl eu_it eu_ru kr_ko zh_cn zh_tw) is used for all. -1: each its own, as the game has it.
struct Lang { const char *code; const wchar_t *name; int from; };
static const Lang langs[] = { {"en", L"English", -1}, {"jp", L"Japanese", 0}, {"fr", L"French", 2}, {"es", L"Spanish", 3}, {"de", L"German", 7}, {"it", L"Italian", 9} };
enum { EN, JP, FR, ES, DE, IT, N_LANGS };

// Every fighter the game has several recordings of (compared by content, 2026-12-25). Squares: ui_chara_<...>; voices: vc_<...>.
struct Known { const char *name; const wchar_t *says; const char *squares, *voices, *langs; };
#define TWO "en jp"
#define FOUR "en jp fr de"
#define SIX "en jp fr es de it"
static const Known known[] = {
    {"marth", L"Marth", 0, 0, TWO}, {"roy", L"Roy", 0, 0, TWO}, {"fox", L"Fox", 0, 0, TWO}, {"purin", L"Jigglypuff", 0, 0, FOUR},
    {"falco", L"Falco", 0, 0, TWO}, {"lucina", L"Lucina", 0, 0, TWO}, {"mewtwo", L"Mewtwo", 0, 0, TWO}, {"chrom", L"Chrom", 0, 0, TWO},
    {"metaknight", L"Meta Knight", 0, 0, TWO}, {"pit", L"Pit", 0, 0, TWO}, {"pitb", L"Dark Pit", 0, 0, TWO}, {"snake", L"Snake", 0, 0, TWO},
    {"ike", L"Ike", 0, 0, TWO}, {"ptrainer", L"Pok\u00e9mon Trainer", "ptrainer pzenigame pfushigisou plizardon", "ptrainer pzenigame pfushigisou", SIX},
    {"sonic", L"Sonic", 0, 0, SIX}, {"lucario", L"Lucario", 0, 0, SIX}, {"wolf", L"Wolf", 0, 0, TWO}, {"wiifit", L"Wii Fit Trainer", 0, 0, SIX},
    {"littlemac", L"Little Mac", 0, 0, TWO}, {"gekkouga", L"Greninja", 0, 0, FOUR}, {"palutena", L"Palutena", 0, 0, TWO},
    {"reflet", L"Robin", 0, 0, TWO}, {"shulk", L"Shulk", 0, 0, TWO}, {"ryu", L"Ryu", 0, 0, TWO}, {"ken", L"Ken", 0, 0, TWO},
    {"kamui", L"Corrin", 0, 0, TWO}, {"bayonetta", L"Bayonetta", 0, 0, TWO}, {"simon", L"Simon", 0, 0, TWO}, {"richter", L"Richter", 0, 0, TWO},
    {"gaogaen", L"Incineroar", 0, 0, FOUR}, {"jack", L"Joker", 0, 0, TWO}, {"brave", L"Hero", 0, 0, TWO}, {"master", L"Byleth", 0, 0, TWO},
    {"element", L"Pyra / Mythra", "element flame_first light_first flame_only light_only eflame elight", "eflame elight element", TWO},
    {"trail", L"Sora", 0, 0, TWO} };

struct Fighter {
    char name[32];
    wchar_t says[32];
    uint64_t tiles[8];                // the low 40 bits of their squares' ids
    int n_tiles;
    char voices[64];
    uint32_t can;                     // the languages: a bit each
    int lang;
    bool swap;                        // (Ryu, see below)
    int n;                            // the entries below, found in the game's tables
    uint64_t entry[BANKS];            // where each file's languages are
    uint32_t slot[BANKS];             // their places in the game's list of loaded files
    uint32_t was[BANKS][LANGS][2];    // them, as the game has them
};
static Fighter who[MOST];
static int n_who;
static uint64_t known_arc;            // the tables `entry` is about
static SRWLOCK lock = SRWLOCK_INIT;

static void logf_(const char *f, ...) {
    char b[400];
    va_list v;
    va_start(v, f);
    vsnprintf(b, sizeof b, f, v);
    va_end(v);
    api->log(b);
}
static uint64_t h40(const char *s) {
    uint32_t c = ~0u;
    size_t n = strlen(s);
    for (size_t i = 0; i < n; i++) {
        c ^= (uint8_t)s[i];
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (c & 1 ? 0xEDB88320u : 0);
    }
    return (uint64_t)n << 32 | (uint32_t)~c;
}
// Windows takes about 5 ms to answer about the game's memory, and drawing waits meanwhile: `find` asks some 2,000 times about the
// same few tables (5 to 10 s at the first character select). They stay for the whole run, so each stretch is asked about once.
static struct { uint64_t lo, hi; } asked[16];
static int n_asked;
static bool readable(uint64_t a, size_t n) {
    for (int i = 0; i < n_asked; i++) if (a >= asked[i].lo && a + n <= asked[i].hi) return true;
    MEMORY_BASIC_INFORMATION m;
    if (a < 0x10000 || !VirtualQuery((void *)a, &m, sizeof m)) return false;
    uint64_t lo = (uint64_t)m.BaseAddress, hi = lo + m.RegionSize;
    if (m.State != MEM_COMMIT || (m.Protect & (PAGE_NOACCESS | PAGE_GUARD)) || a + n > hi) return false;
    if (int i = n_asked; i < 16) { asked[i] = { lo, hi }; MemoryBarrier(); n_asked = i + 1; }   // (counted once it is whole)
    return true;
}

// ---- the settings ------------------------------------------------------------------------------------------------
static wchar_t ini[MAX_PATH + 60];
static const char *const HEAD =
    "; Voice Language: the language of each fighter's battle voice, for every fighter the game has several recordings of.\n"
    "; On the character select, hold your token over one of them and press Y to change it.\n"
    "; en = the game's own language (English, unless your game is set to another), jp = Japanese, fr = French, es = Spanish,\n"
    "; de = German, it = Italian. Most fighters have en and jp only.\n";
static void save() {
    FILE *f = ini[0] ? _wfopen(ini, L"wb") : 0;
    if (!f) return;
    fputs(HEAD, f);
    for (int i = 0; i < n_who; i++) fprintf(f, "%s = %s\n", who[i].name, langs[who[i].lang].code);
    fclose(f);
}
static int lang_of(const char *s) {
    if (!_stricmp(s, "ja") || !_stricmp(s, "japanese")) return JP;
    for (int k = 0; k < N_LANGS; k++) if (!_stricmp(s, langs[k].code)) return k;
    return EN;
}
template <class F> static void words(const char *s, F f) {
    char w[40];
    int u;
    while (sscanf(s, " %39s%n", w, &u) == 1) { f(w); s += u; }
}
static void add(const char *name, int lang) {
    if (!*name || strlen(name) > 30) return;
    for (int i = 0; i < n_who; i++) if (!strcmp(who[i].name, name)) { if (who[i].can >> lang & 1) who[i].lang = lang; return; }
    if (n_who == MOST) return;
    Fighter &w = who[n_who++];
    memset(&w, 0, sizeof w);
    strcpy(w.name, name);
    const Known *k = 0;
    for (const Known &q : known) if (!strcmp(q.name, name)) k = &q;
    if (k) wcscpy(w.says, k->says);
    else {
        for (int i = 0; name[i]; i++) w.says[i] = (uint8_t)name[i];
        if (w.says[0] >= 'a' && w.says[0] <= 'z') w.says[0] -= 32;
    }
    words(k && k->squares ? k->squares : name, [&](const char *s) {
        char t[64];
        snprintf(t, sizeof t, "ui_chara_%s", s);
        if (w.n_tiles < 8) w.tiles[w.n_tiles++] = h40(t);
    });
    strcpy(w.voices, k && k->voices ? k->voices : name);
    words(k ? k->langs : TWO, [&](const char *s) { w.can |= 1u << lang_of(s); });
    w.lang = w.can >> lang & 1 ? lang : EN;
}
static void load() {
#ifdef SK_SWITCH
    wcscpy(ini, L"sd:/ultimate/voice_language");
    CreateDirectoryW(ini, 0);
    wcscat(ini, L"/voice_language.ini");
#else
    DWORD n = GetEnvironmentVariableW(L"VOICE_LANGUAGE_DIR", ini, MAX_PATH);   // (tests)
    if (!n || n >= MAX_PATH) {
        HMODULE me = 0;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&load, &me);
        n = GetModuleFileNameW(me, ini, MAX_PATH);
        for (int up = 0; up < 4 && n && n < MAX_PATH; up++) {   // mods/<this>/native/voice_language.dll
            wchar_t *s = wcsrchr(ini, L'\\');
            if (!s) { n = 0; break; }
            *s = 0;
        }
        if (!n || n >= MAX_PATH || wcslen(ini) > MAX_PATH - 40) ini[0] = 0;
        else {
            wcscat(ini, L"\\config");
            DWORD a = GetFileAttributesW(ini);
            if (a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_DIRECTORY)) ini[0] = 0;
            else wcscat(ini, L"\\voice_language");
        }
    }
    if (ini[0]) { CreateDirectoryW(ini, 0); wcscat(ini, L"\\voice_language.ini"); }
#endif
    FILE *f = ini[0] ? _wfopen(ini, L"rb") : 0;
    for (const Known &k : known) add(k.name, !strcmp(k.name, "marth") || !strcmp(k.name, "roy") ? JP : EN);
    if (!f) { save(); return; }
    char line[200];
    while (fgets(line, sizeof line, f)) {
        char name[40], lang[16];
        if (line[0] == ';' || sscanf(line, " %31[a-z0-9_] = %15[a-zA-Z]", name, lang) != 2) continue;
        add(name, lang_of(lang));
    }
    fclose(f);
    save();   // (fighters an older version did not list)
}

// ---- the languages' entries --------------------------------------------------------------------------------------
// Ryu: another mod (Sakura) replaces his file and "Original Ryu Voice" puts his back, so there is one recording for all here.
// That mod also brings his Japanese one as a file of its own, vc_ryu_c98; each costume's path is then pointed at one or the other.
struct Swap { uint64_t path, own; int kind; };   // where the path's word is, what it says, sound or bank
static Swap swaps[16];
static int n_swaps, ryu = -1;
static uint64_t jp_file[2];                      // the words of the Japanese files (0: not here)
struct Want { uint64_t hash; int who; int kind; };
static int by_hash(const void *a, const void *b) { uint64_t x = ((const Want *)a)->hash, y = ((const Want *)b)->hash; return x < y ? -1 : x > y; }
static void find(uint64_t arc) {
    known_arc = arc;
    uint64_t head = u64(arc + 0x38), paths = u64(arc + 0x60), indices = u64(arc + 0x68), infos = u64(arc + 0x90), entries = u64(arc + 0x98);
    static Want want[MOST * VOICES * 16];
    int nw = 0;
    for (int i = 0; i < n_who; i++) {
        who[i].n = 0;
        who[i].swap = false;
        words(who[i].voices, [&](const char *v) {
            for (int q = 0; q < 16 && nw < (int)(sizeof want / sizeof *want); q++) {   // the game's 8 costumes, two files each
                char p[120];
                snprintf(p, sizeof p, "sound/bank/fighter_voice/vc_%s_c%02d.%s", v, q >> 1, q & 1 ? "nus3bank" : "nus3audio");
                want[nw].hash = h40(p);
                want[nw].kind = q & 1;
                want[nw++].who = i;
            }
        });
    }
    if (!readable(head, 8)) return;
    uint32_t n = u32(head + 4);
    if (!readable(paths, 32ull * n)) return;
    qsort(want, nw, sizeof *want, by_hash);
    n_swaps = 0;
    ryu = -1;
    jp_file[0] = jp_file[1] = 0;
    for (int i = 0; i < n_who; i++) if (!strcmp(who[i].name, "ryu")) ryu = i;
    const uint64_t jp_h[2] = { h40("sound/bank/fighter_voice/vc_ryu_c98.nus3audio"), h40("sound/bank/fighter_voice/vc_ryu_c98.nus3bank") };
    for (uint32_t k = 0; k < n; k++) {
        uint64_t v = u64(paths + 32ull * k), h = v & 0xFFFFFFFFFFull;
        for (int q = 0; q < 2; q++) if (h == jp_h[q]) jp_file[q] = v;
        int lo = 0, hi = nw;
        while (lo < hi) { int m = (lo + hi) / 2; if (want[m].hash < h) lo = m + 1; else hi = m; }
        if (lo == nw || want[lo].hash != h) continue;
        Fighter &w = who[want[lo].who];
        uint64_t at = indices + 8 * (v >> 40);
        if (!readable(at, 8)) continue;
        uint64_t info = infos + 16ull * u32(at + 4);
        if (!readable(info, 16)) continue;
        if (!(u32(info + 12) & REGIONAL)) {   // (one recording for all, or a mod's)
            if (want[lo].who == ryu && n_swaps < 16) swaps[n_swaps++] = { paths + 32ull * k, v, want[lo].kind };
            continue;
        }
        uint64_t e = entries + 12ull * (u32(info + 8) + 1);
        if (!readable(e, 12 * LANGS)) continue;
        bool have = w.n == BANKS;
        for (int q = 0; q < w.n; q++) have |= w.entry[q] == e;   // (costumes that share a file)
        if (have) continue;
        w.entry[w.n] = e;
        w.slot[w.n] = (uint32_t)(v >> 40);
        for (int r = 0; r < LANGS; r++) { w.was[w.n][r][0] = u32(e + 12 * r); w.was[w.n][r][1] = u32(e + 12 * r + 4); }
        w.n++;
    }
    if (ryu >= 0 && n_swaps && jp_file[0] && jp_file[1]) who[ryu].swap = true;
    int found = 0;
    for (int i = 0; i < n_who; i++) {
        found += who[i].n > 0 || who[i].swap;
        if ((!who[i].n && !who[i].swap) || verbose) logf_("[voice] %s: %d files%s, %s", who[i].name, who[i].n, who[i].swap ? " and one of ours" : "", who[i].n || who[i].swap ? langs[who[i].lang].code : "no second language, left alone");
    }
    logf_("[voice] %d fighters can change", found);
}
static void apply() {
    AcquireSRWLockExclusive(&lock);
    uint64_t fs = u64(FILES), p = readable(fs, 0x80) ? u64(fs + 0x78) : 0, arc = readable(p, 8) ? u64(p) : 0;
    if (readable(arc, 0xA0) && u64(arc) == 0xABCDEF9876543210ull) {
        if (arc != known_arc) find(arc);
        for (int i = 0; i < n_who; i++) for (int b = 0; b < who[i].n; b++) {
            uint64_t e = who[i].entry[b];
            int from = langs[who[i].lang].from;
            for (int r = 0; r < LANGS; r++) {
                const uint32_t *w = who[i].was[b][from < 0 ? r : from];
                uint64_t two = (uint64_t)w[1] << 32 | w[0];   // (both words in one store: a load never sees half)
                if (u64(e + 12 * r) != two) memcpy((void *)(e + 12 * r), &two, 8);
            }
        }
        if (ryu >= 0 && who[ryu].swap) for (int i = 0; i < n_swaps; i++) {
            uint64_t v = who[ryu].lang == JP ? (swaps[i].own & 0xFFFFFFFFFFull) | (jp_file[swaps[i].kind] >> 40 << 40) : swaps[i].own;
            if (u64(swaps[i].path) != v) u64(swaps[i].path) = v;
        }
    }
    ReleaseSRWLockExclusive(&lock);
}
static void files_(Ctx *c, void *) { apply(); o_files(c); }   // a player's files are asked for (every mode)

// ---- a change while the fighter is already loaded ----------------------------------------------------------------
// The game loads the fighters of the character select ahead of the match and keeps them in a list (also after a match),
// so a changed language would not be read. They are taken out of the list, and put back once the voice is unloaded.
#define PRELOADS GAME(0x71052B94D8ull)
static const uint64_t PUT_IN = 0x710066DED0ull, TAKE_OUT = 0x710066E300ull;
static struct Key { uint8_t b[0x20]; } keys[16];   // (fighter, costume and what else the game compares)
static int n_keys, wait_frames;
static Fighter *waiting;

static uint64_t preloads() {
    uint64_t p = u64(PRELOADS);
    return p ? u64(p) : 0;
}
static bool loaded(const Fighter *w) {
    uint64_t fs = u64(FILES), d = readable(fs, 0x18) ? u64(fs + 0x10) : 0;
    for (int b = 0; b < w->n; b++) {
        uint64_t e = d + 24ull * w->slot[b];
        if (d && readable(e, 24) && u64(e)) return true;
    }
    if (w->swap) for (int i = 0; i <= n_swaps; i++) {
        uint64_t e = d + 24ull * ((i < n_swaps ? swaps[i].own : jp_file[0]) >> 40);
        if (d && readable(e, 24) && u64(e)) return true;
    }
    return false;
}
static void call2(Ctx *c, uint64_t fn, uint64_t a, uint64_t b) {
    uint64_t keep[32];
    memcpy(keep, c->x, sizeof keep);
    c->x[0] = a;
    c->x[1] = b;
    api->call(c, fn);
    memcpy(c->x, keep, sizeof keep);
}
static void take_out(Ctx *c, Fighter *w) {
    uint64_t list = preloads();
    if (!list || !loaded(w)) return;
    int first = n_keys;
    for (uint64_t n = u64(list + 8); n && n != list && n_keys < 16; n = u64(n + 8)) memcpy(&keys[n_keys++], (void *)(n + 0x10), 0x20);
    for (int i = first; i < n_keys; i++) call2(c, TAKE_OUT, list, (uint64_t)&keys[i]);
    waiting = w;
    wait_frames = 0;
    if (verbose) logf_("[voice] %d preloaded fighters taken out", n_keys - first);
}
static void put_back(Ctx *c) {
    if (!n_keys || (loaded(waiting) && ++wait_frames < 180)) return;
    if (verbose) logf_("[voice] %d put back after %d frames%s", n_keys, wait_frames, loaded(waiting) ? " (still loaded)" : "");
    uint64_t list = preloads();
    for (int i = 0; list && i < n_keys; i++) call2(c, PUT_IN, list, (uint64_t)&keys[i]);   // (one that is there already stays)
    n_keys = 0;
}

// ---- the character select ----------------------------------------------------------------------------------------
static uint64_t title;                         // the title bar's text box
static wchar_t theirs[200], mine[200], bar[200];   // the last text of someone else's, ours, and what is there now
static bool our_text;
static bool (*random_menu)();                  // Random Plus: its menu is open (the bar and the buttons are its)

static void find_random_plus() {
    HMODULE rp = GetModuleHandleW(L"random_plus.dll");
    if (rp) random_menu = (bool (*)())GetProcAddress(rp, "random_plus_menu_open");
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
    wcscpy(bar, t);
}
static void pane_(Ctx *c, void *) {   // the title bar is made
    uint64_t out = c->x[8], from = c->x[30];
    o_pane(c);
    if (from != 0x7101A24528ull) return;
    uint64_t p = u64(out + 8);
    title = p ? u64(p + 0x10) : 0;
    theirs[0] = mine[0] = bar[0] = 0;
    n_keys = 0;
#ifdef SK_SWITCH
    if (!random_menu) find_random_plus();
#endif
    apply();
}
static void text_(Ctx *c, void *) {
    if (title && !our_text && c->x[0] == title && c->x[1]) {
        size_t n = (uint32_t)c->x[2];
        if (n > 199) n = 199;
        memcpy(bar, (void *)c->x[1], 2 * n);
        bar[n] = 0;
        // (Not theirs: ours, put back by another mod, and what Random Plus writes while its menu is open.)
        bool menu = random_menu && random_menu() && c->x[30] != GAME_TEXT;
        if (wcscmp(bar, mine) && !menu) wcscpy(theirs, bar);
    }
    o_text(c);
}
static Fighter *under(uint64_t s, uint64_t hand) {   // the fighter of ours a hand points at
    uint64_t body = u64(hand + 0x20), place = body ? u64(body + 0x100) : 0, tiles = u64(s + 0xDD0);
    if (!place || !tiles) return 0;
    float x = *(float *)(place + 0x60), y = *(float *)(place + 0x64);
    for (uint64_t t = u64(tiles), e = u64(tiles + 8); t != e; t += TILE) {
        const float *b = (const float *)(t + 0x48);
        if (x < b[0] || x > b[1] || y < b[2] || y > b[3]) continue;
        for (int i = 0; i < n_who; i++) if (who[i].n || who[i].swap)
            for (int q = 0; q < who[i].n_tiles; q++) if (who[i].tiles[q] == (u64(t) & 0xFFFFFFFFFFull)) return &who[i];
        return 0;
    }
    return 0;
}
static void css_(Ctx *c, void *) {   // each frame, before the game reads the pads
    uint64_t s = c->x[0], pads[HANDS];
    uint32_t y[HANDS];
    int n = 0;
    Fighter *at = 0, *changed = 0;
    bool busy = random_menu && random_menu();
    if (title && !busy) {
        uint64_t b = u64(s + 0x238), e = u64(s + 0x240);
        for (int i = 0; b != e && i < HANDS; b += 0x10, i++) {
            uint64_t h = u64(b + 8), pad = h ? u64(h + 0x10) : 0;
            if (pad) pad = u64(pad + 8);
            if (!pad || !u8(h + 0x36) || (int)u32(h + 0x30) < 0) continue;   // (in use, with a token)
            Fighter *w = under(s, h);
            if (!w) continue;
            at = w;
            if (!u32(pad + PAD_Y)) continue;
            if (u32(pad + PAD_Y) & 2) {
                do w->lang = (w->lang + 1) % N_LANGS; while (!(w->can >> w->lang & 1));
                changed = w;
                apply();
                save();
                logf_("[voice] %s: %s", w->name, langs[w->lang].code);
            }
            pads[n] = pad;
            y[n++] = u32(pad + PAD_Y);
            u32(pad + PAD_Y) = 0;
        }
    }
    o_css(c);
    for (int i = 0; i < n; i++) u32(pads[i] + PAD_Y) = y[i];
    if (changed) take_out(c, changed);
    else put_back(c);
    if (!title || (random_menu && random_menu())) return;
    if (at) {
        wchar_t t[200];
        swprintf(t, 200, L"%ls: %ls   Y: Change", at->says, langs[at->lang].name);
        if (wcscmp(t, bar)) { wcscpy(mine, t); write(c, t); }
    } else if (mine[0] && !wcscmp(bar, mine)) {
        write(c, theirs);
        mine[0] = 0;
    }
}
extern "C" MOD_EXPORT void mod_init(const HookApi *a) {
    api = a;
    const char *f = getenv("VOICE_LANGUAGE_LOG");
    verbose = f && *f && *f != '0';
    load();
#ifndef SK_SWITCH   // (there the plugins start one by one: asked when the character select opens)
    find_random_plus();
#endif
    struct { uint64_t at; HookFn fn; HookOrig *orig; } h[] = {
        {0x7101A2B570ull, css_, &o_css}, {0x7103776910ull, pane_, &o_pane}, {SET_TEXT, text_, &o_text}, {0x710066DCF0ull, files_, &o_files} };
    int ids[4];
    bool ok = true;
    for (int i = 0; i < 4; i++) ok &= (ids[i] = api->install(h[i].at, h[i].fn, 0, h[i].orig)) != 0;
    if (ok) { logf_("[voice] ready: %d fighters%s", n_who, random_menu ? "" : " (Random Plus is not here)"); return; }
    for (int id : ids) if (id) api->remove(id);
    api->log("[voice] OFF: the game did not take the hooks");
}
