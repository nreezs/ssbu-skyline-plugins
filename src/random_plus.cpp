// Random Plus (PC port) - Miis in Random, drawn in two steps, and what Random may give each player.
//
//   1. Random draws from the fighters that player allows, where "Mii" is ONE more candidate however many Miis are saved.
//   2. When it lands on Mii, a second, even draw picks which one: a saved Mii that player allows, or "Random Mii", made
//      on the spot: a type, an outfit and a hat among those unlocked that fit, and special moves, all random.
//
// The game's own Random code already knows how to play a saved Mii (name, hat, outfit, specials): this mod adds the
// Mii candidate at the moment of the draw and decides the second draw; the game's list is not changed. The fighter and Mii
// parts only act in regular Smash, never online; the stage lists also serve online Battle Arenas ("arenas" below).
// Settings: config/random_plus/random_plus.ini (first copied from the one beside the DLL), read at each character select. Players change their own lists on the
// character select itself: X with a token in hand (see "the menu" below).
// Groups (random_groups.txt, same folder): a list may name one with @, "@Melee+, -@Shotos". A player who has picked a
// name tag uses that name's lists ("ANNA.fighters = ..." in random_plus.ini), made the first time they open the menu.
#include "hook.h"
#include "stage_names.h"
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef SK_SWITCH   // the Skyline plugin (custom-mods/switch): the game is loaded anywhere, and thread_local isn't there
#define GAME(a) sk_game(a)
#define thread_local
#else
#define GAME(a) (a)
#endif

static const HookApi *api;
static HookOrig orig_resolve, orig_pop, orig_ids, orig_panel, orig_chars, orig_update, orig_pane, orig_text;

static uint32_t &u32_at(uint64_t a) { return *(uint32_t *)a; }
static uint64_t &u64_at(uint64_t a) { return *(uint64_t *)a; }

#define MII_DB GAME(0x7105324AE8ull)
#define ROSTER GAME(0x710532F730ull)
static const uint64_t REC = 0x1C0, REC_CHARA = 0x1A0, REC_NAME = 0x118;
static bool none(uint64_t chara) { return (chara >> 56) == 0xC1 && !(chara & 0xFFFFFFFFFFull); }

static volatile bool in_smash;          // the character select of regular Smash is open
static bool force_mii, force_spot, verbose;   // tests: Random always lands on Mii (2: on Random Mii); every draw in the log
static thread_local int player = -1;    // whose Random is being drawn (0-7)
static thread_local int panel_player = -1;
static thread_local bool is_picked;      // the second draw was made:
static thread_local uint32_t picked;    //   the saved Mii (0: the game's default one)
static thread_local uint32_t face;      //   Random Mii's face: a saved Mii, or 0 for the plain one
static thread_local bool on_the_spot;   //   "Random Mii": its type, outfit, hat and moves are random

static void logf_(const char *f, ...) {
    char b[400];
    va_list v;
    va_start(v, f);
    vsnprintf(b, sizeof b, f, v);
    va_end(v);
    api->log(b);
}

// ---- settings --------------------------------------------------------------------------------------------------
#ifdef SK_SWITCH
enum { MAX_MIIS = 128, MAX_LIST = 128, NAME = 64 };   // (a plugin has little memory)
#else
enum { MAX_MIIS = 128, MAX_LIST = 512, NAME = 64 };
#endif
      // (the game saves up to 99 Mii Fighters)
struct List { bool only; int n, out; char names[MAX_LIST][NAME]; char without[MAX_LIST][NAME]; };   // all zero: everything
#ifdef SK_SWITCH
enum { MAX_NAMES = 8, MAX_GROUPS = 80, GROUP_LIST = 100 };
#else
enum { MAX_NAMES = 24, MAX_GROUPS = 96, GROUP_LIST = 200 };
#endif
struct GList { bool only; int n, out; char names[GROUP_LIST][NAME]; char without[24][NAME]; };
struct Group { char name[NAME]; GList l; };
struct Named { char who[NAME]; bool has_f, has_m, has_s; List f, m, s; };   // a name tag's own lists (fighters, Miis, stages)
enum { PICK_ROTATION, PICK_LOSER, PICK_RANDOM, PICK_GAME };
struct Settings { int arena_pick; char arena_name[NAME]; bool miis, random_mii, menu, has_stages; char face[NAME]; List mii[8], fighter[8], stages; int names; Named named[MAX_NAMES]; };
struct Groups { int n; Group g[MAX_GROUPS]; };
static Groups groups, stage_groups;   // (read with the settings, under the same lock)
static Settings set;
static SRWLOCK lock = SRWLOCK_INIT;
static HMODULE self;
static const char RANDOM_MII[] = "Random Mii";

static char *trim(char *s) {
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
    char *e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n')) *--e = 0;
    return s;
}
#ifndef SK_SWITCH
static void in_mod(wchar_t path[MAX_PATH + 40], const wchar_t *file) {
    DWORD n = GetModuleFileNameW(self, path, MAX_PATH);
    while (n && path[n - 1] != L'\\') n--;
    path[n] = 0;
    wcscat(path, file);
}
// Where the player's own files are: config/random_plus of the OpenSmash folder. Not beside the DLL: the lobby only pairs
// players whose mod folders hold files of the same sizes (runtime/net_relay.c, mod_tree_hash), so nothing there may change.
#endif
static wchar_t own_dir[MAX_PATH];   // (with a backslash at its end; empty: beside the DLL)
static void beside(wchar_t path[MAX_PATH + 40], const wchar_t *file) {
#ifndef SK_SWITCH
    if (!own_dir[0]) { in_mod(path, file); return; }
#endif
    wcscpy(path, own_dir);
    wcscat(path, file);
}
static const char STAGE_HELP[] =
    "\r\n; ---- stages ----------------------------------------------------------------------------------------------\r\n"
    "; The stages Random may give: all, only some, or all but some, as with fighters. A stage's name means all its forms;\r\n"
    "; for one form write it after the name:  stages = all, -Pac-Land (Normal)   (Normal, Battlefield, Omega)\r\n"
    "; Groups are in random_stage_groups.txt:  stages = @Legal   stages = all, -@Gimmicky, Golden Plains (Omega)\r\n"
    "; For one person, by name tag (or online nickname in an arena):  ANNA.stages = @Melee, @Movement\r\n"
    "stages = all\r\n\r\n"
    "; Online Battle Arenas: before each match one player's stage list decides the stage, while their stage choice is Random.\r\n"
    "; Whose turn it is, set by the host (in the lobby: Y for the rules, then L / R):  rotation, loser (who lost the last match), random, game (as without this mod)\r\n"
    "arena_picker = rotation\r\n"
    "; Whose stage list yours is in an arena, if not your online nickname's:  arena_name = ANNA\r\n"
    "arena_name =\r\n";
#ifdef SK_SWITCH
static void find_own_dir() { wcscpy(own_dir, L"sd:/ultimate/random_plus/"); }   // (its files: switch/random-plus/src/lib.rs)
#else
static void find_own_dir() {
    wchar_t d[MAX_PATH + 40], from[MAX_PATH + 40], to[MAX_PATH + 40];
    DWORD n = GetEnvironmentVariableW(L"RANDOM_PLUS_DIR", d, MAX_PATH - 40);   // (tests)
    if (!n || n >= MAX_PATH - 40) {
        in_mod(d, L"..\\..\\..\\config");
        DWORD a = GetFileAttributesW(d);
        if (a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_DIRECTORY) || wcslen(d) > MAX_PATH - 60) return;
        wcscat(d, L"\\random_plus");
    }
    if (!CreateDirectoryW(d, 0) && GetLastError() != ERROR_ALREADY_EXISTS) return;
    wcscat(d, L"\\");
    wcscpy(own_dir, d);
    static const wchar_t *const FILES[] = {L"random_plus.ini", L"random_groups.txt", L"random_stage_groups.txt"};
    for (const wchar_t *file : FILES) {   // the first time: the mod's
        in_mod(from, file);
        beside(to, file);
        if (!CopyFileW(from, to, TRUE) || wcscmp(file, L"random_plus.ini")) continue;
        static char all[1 << 18];
        FILE *h = _wfopen(to, L"rb");
        size_t k = h ? fread(all, 1, sizeof all - 1, h) : 0;
        if (h) fclose(h);
        all[k] = 0;
        if (k && k < sizeof all - 1 && !strstr(all, "arena_picker"))
            if ((h = _wfopen(to, L"ab"))) { fputs(STAGE_HELP, h); fclose(h); }
    }
}
#endif
// "all", "none", "A, B" (only these) or "-A, -B" (all but these). A backslash before a character takes it as part of the name.
template <class L> static void read_list(L &l, char *v) {
    bool all = !*v || *v == '-';
    while (*v) {
        char name[NAME];
        int n = 0;
        while (*v == ' ' || *v == '\t') v++;
        bool plain = *v != '\\', out = *v == '-';
        if (out) { v++; while (*v == ' ' || *v == '\t') v++; }
        int keep = 0;   // (spaces at the end are not part of the name)
        for (; *v && *v != ','; v++) {
            bool literal = *v == '\\' && v[1];
            if (literal) v++;
            if (n < NAME - 1) name[n++] = *v;
            if (literal || (*v != ' ' && *v != '\t')) keep = n;
        }
        if (*v) v++;
        name[keep] = 0;
        if (plain && !out && !_stricmp(name, "all")) all = true;
        else if (!*name || (plain && !out && !_stricmp(name, "none"))) continue;
        else if (out) { if (l.out < (int)(sizeof l.without / NAME)) strcpy(l.without[l.out++], name); }
        else if (l.n < (int)(sizeof l.names / NAME)) strcpy(l.names[l.n++], name);
    }
    l.only = !all;
}
static void write_name(FILE *h, const char *name, bool out) {
    if (out) fputc('-', h);
    if (*name == '-' || *name == ' ' || (!out && (!_stricmp(name, "all") || !_stricmp(name, "none")))) fputc('\\', h);
    for (const char *p = name; *p; p++) {
        if (*p == ',' || *p == '\\' || (*p == ' ' && !p[1])) fputc('\\', h);
        fputc(*p, h);
    }
}
static void write_list(FILE *h, const char *key, const List &l, const char *eol) {
    fprintf(h, "%s = ", key);
    int k = 0;
    if (l.only) for (int i = 0; i < l.n; i++) { if (k++) fputs(", ", h); write_name(h, l.names[i], false); }
    if (!k && l.only) fputs("none", h);
    else for (int i = 0; i < l.out; i++) { if (k++) fputs(", ", h); write_name(h, l.without[i], true); }
    if (!k && !l.only) fputs("all", h);
    fputs(eol, h);
}
enum { LINE = 1 << 17 };
// Which list a line of random_plus.ini sets: 0 to 7 a player's Miis, 8 to 15 their fighters; -1: none.
static int line_of(const char *k) {
    if ((k[0] != 'p' && k[0] != 'P') || k[1] < '1' || k[1] > '8') return -1;
    if (!k[2] || !_stricmp(k + 2, "_miis")) return k[1] - '1';
    return _stricmp(k + 2, "_fighters") ? -1 : 8 + k[1] - '1';
}
static List &list_of(Settings &f, int which) { return which < 8 ? f.mii[which] : f.fighter[which - 8]; }
// "ANNA.fighters" / "ANNA.miis" / "ANNA.stages": a name tag's lists. Returns the name's length, and which list
// (0 fighters, 1 Miis, 2 stages).
static int named_key(const char *k, int *kind) {
    const char *dot = strrchr(k, '.');
    if (!dot || dot == k || dot - k >= NAME) return 0;
    if (!_stricmp(dot, ".fighters")) *kind = 0;
    else if (!_stricmp(dot, ".miis")) *kind = 1;
    else if (!_stricmp(dot, ".stages")) *kind = 2;
    else return 0;
    return (int)(dot - k);
}
static Named *find_named(Settings &f, const char *who, bool create);
// [Group name] then its list, on one or more lines (random_groups.txt: fighters; random_stage_groups.txt: stages).
static void read_groups(const wchar_t *file, Groups &g) {
    wchar_t path[MAX_PATH + 40];
    memset(&g, 0, sizeof g);
    beside(path, file);
    if (FILE *h = _wfopen(path, L"rb")) {   // [Group name] then its list, on one or more lines
        static char line[LINE];
        Group *at = 0;
        bool first = true;
        while (fgets(line, sizeof line, h)) {
            char *s = line;
            if (!strncmp(s, "\xEF\xBB\xBF", 3)) s += 3;
            s = trim(s);
            if (!*s || *s == ';' || *s == '#') continue;
            if (*s == '[') {
                char *e = strchr(s, ']');
                if (!e || g.n == MAX_GROUPS) { at = 0; continue; }
                *e = 0;
                at = &g.g[g.n++];
                snprintf(at->name, NAME, "%s", trim(s + 1));
                first = true;
                continue;
            }
            if (!at) continue;
            GList more = {};   // (a group may run over several lines)
            read_list(more, s);
            if (first) at->l.only = more.only;
            else if (!more.only) at->l.only = false;
            for (int i = 0; i < more.n && at->l.n < GROUP_LIST; i++) strcpy(at->l.names[at->l.n++], more.names[i]);
            for (int i = 0; i < more.out && at->l.out < 24; i++) strcpy(at->l.without[at->l.out++], more.without[i]);
            first = false;
        }
        fclose(h);
    }
}
static SRWLOCK reading = SRWLOCK_INIT;   // (one reader of the files at a time)
static void read_settings_();
static void read_settings() { AcquireSRWLockExclusive(&reading); read_settings_(); ReleaseSRWLockExclusive(&reading); }
static void read_settings_() {
    static Settings f;
    wchar_t path[MAX_PATH + 40];
    beside(path, L"random_plus.ini");
    memset(&f, 0, sizeof f);
    f.miis = f.random_mii = f.menu = true;
    if (FILE *h = _wfopen(path, L"rb")) {
        static char line[LINE];
        while (fgets(line, sizeof line, h)) {
            char *s = line;
            if (!strncmp(s, "\xEF\xBB\xBF", 3)) s += 3;
            s = trim(s);
            char *eq = strchr(s, '=');
            if (!*s || *s == ';' || *s == '#' || *s == '[' || !eq) continue;
            *eq = 0;
            char *k = trim(s), *v = trim(eq + 1);
            bool on = _stricmp(v, "off") && strcmp(v, "0");
            if (!_stricmp(k, "miis")) f.miis = on;
            else if (!_stricmp(k, "random_mii")) f.random_mii = on;
            else if (!_stricmp(k, "random_mii_face")) snprintf(f.face, NAME, "%s", v);
            else if (!_stricmp(k, "menu")) f.menu = on;
            else if (!_stricmp(k, "arena_name")) snprintf(f.arena_name, NAME, "%s", v);
            else if (!_stricmp(k, "arena_picker")) f.arena_pick = !_strnicmp(v, "los", 3) ? PICK_LOSER : !_stricmp(v, "random") ? PICK_RANDOM : on && _stricmp(v, "game") ? PICK_ROTATION : PICK_GAME;
            else if (!_stricmp(k, "stages")) { memset(&f.stages, 0, sizeof f.stages); read_list(f.stages, v); f.has_stages = true; }
            else if (line_of(k) >= 0) {
                List &l = list_of(f, line_of(k));
                memset(&l, 0, sizeof l);
                read_list(l, v);
            } else {
                int kind;
                int n = named_key(k, &kind);
                if (!n) continue;
                char who[NAME];
                memcpy(who, k, n);
                who[n] = 0;
                Named *x = find_named(f, trim(who), true);
                if (!x) continue;
                List &l = kind == 1 ? x->m : kind == 2 ? x->s : x->f;
                memset(&l, 0, sizeof l);
                read_list(l, v);
                (kind == 1 ? x->has_m : kind == 2 ? x->has_s : x->has_f) = true;
            }
        }
        fclose(h);
    }
    static Groups g, sg;
    read_groups(L"random_groups.txt", g);
    read_groups(L"random_stage_groups.txt", sg);
    AcquireSRWLockExclusive(&lock);
    memcpy(&set, &f, sizeof set);
    memcpy(&groups, &g, sizeof groups);
    memcpy(&stage_groups, &sg, sizeof stage_groups);
    ReleaseSRWLockExclusive(&lock);
}
static Named *find_named(Settings &f, const char *who, bool create) {
    for (int i = 0; i < f.names; i++) if (!_stricmp(f.named[i].who, who)) return &f.named[i];
    if (!create || f.names == MAX_NAMES || !*who) return 0;
    Named *x = &f.named[f.names++];
    memset(x, 0, sizeof *x);
    snprintf(x->who, NAME, "%s", who);
    return x;
}
// Puts one line in random_plus.ini under its key ("p1_fighters", "ANNA.miis"); every other line stays as it is.
static bool save_line(const char *key, const List *l, const char *value) {   // (a list, or a plain value)
    wchar_t path[MAX_PATH + 40], fresh[MAX_PATH + 40];
    beside(path, L"random_plus.ini");
    beside(fresh, L"random_plus.ini.new");
    FILE *in = _wfopen(path, L"rb"), *out = _wfopen(fresh, L"wb");
    if (!out) { if (in) fclose(in); return false; }
    const char *eol = "\r\n";
    bool done = false, ended = true;
    AcquireSRWLockShared(&lock);
    if (in) {
        static char line[LINE], k[128];
        while (fgets(line, sizeof line, in)) {
            size_t n = strlen(line);
            ended = n && line[n - 1] == '\n';
            if (ended) eol = n > 1 && line[n - 2] == '\r' ? "\r\n" : "\n";
            const char *s = line + (strncmp(line, "\xEF\xBB\xBF", 3) ? 0 : 3), *eq = strchr(s, '=');
            bool mine = false;
            if (eq && eq - s < (int)sizeof k && *s != ';' && *s != '#') {
                memcpy(k, s, eq - s);
                k[eq - s] = 0;
                mine = !_stricmp(trim(k), key);
            }
            if (!mine) { fputs(line, out); continue; }
            if (!done) l ? write_list(out, key, *l, eol) : (void)fprintf(out, "%s = %s%s", key, value, eol);
            done = ended = true;   // (the last line of a kind used to count: now there is one)
        }
        fclose(in);
    }
    if (!ended) fputs(eol, out);
    if (!done) l ? write_list(out, key, *l, eol) : (void)fprintf(out, "%s = %s%s", key, value, eol);
    ReleaseSRWLockShared(&lock);
    bool ok = !ferror(out);
    ok = !fclose(out) && ok;
    if (ok) ok = MoveFileExW(fresh, path, MOVEFILE_REPLACE_EXISTING) != 0;
    if (!ok) DeleteFileW(fresh);
    return ok;
}
static bool save_list(const char *key, const List &l) { return save_line(key, &l, 0); }
// Fighter names may be typed without minding capitals or accents ("pokemon trainer"); a Mii's is spelled as in the game.
static bool same(const char *a, const char *b, bool exact) {
    if (exact) return !strcmp(a, b);
    wchar_t x[NAME], y[NAME];
    if (!MultiByteToWideChar(CP_UTF8, 0, a, -1, x, NAME) || !MultiByteToWideChar(CP_UTF8, 0, b, -1, y, NAME)) return false;
    return CompareStringEx(LOCALE_NAME_INVARIANT, LINGUISTIC_IGNORECASE | LINGUISTIC_IGNOREDIACRITIC, x, -1, y, -1, 0, 0, 0) == CSTR_EQUAL;
}
static const Group *group(const char *name) {   // (lock held)
    for (int i = 0; i < groups.n; i++) if (same(groups.g[i].name, name, false)) return &groups.g[i];
    return 0;
}
template <class L> static bool allowed_(const L &l, const char *name, bool exact, int depth);
// One entry of a list against a name: "@Melee" stands for every fighter of that group (fighters only).
static bool matches(const char *entry, const char *name, bool exact, int depth) {
    if (!exact && entry[0] == '@') {
        const Group *g = depth < 6 ? group(entry + 1) : 0;
        return g && allowed_(g->l, name, false, depth + 1);
    }
    return same(entry, name, exact);
}
template <class L> static bool allowed_(const L &l, const char *name, bool exact, int depth) {   // (lock held)
    for (int i = 0; i < l.out; i++) if (matches(l.without[i], name, exact, depth)) return false;
    if (!l.only) return true;
    for (int i = 0; i < l.n; i++) if (matches(l.names[i], name, exact, depth)) return true;
    return false;
}
static bool allowed(const List &l, const char *name, bool exact) { return allowed_(l, name, exact, 0); }
static void drop(char names[MAX_LIST][NAME], int &n, const char *name, bool exact) {
    for (int i = n - 1; i >= 0; i--) if (same(names[i], name, exact)) { n--; if (i != n) memcpy(names[i], names[n], NAME); }
}
static void allow(List &l, const char *name, bool exact, bool on) {   // (lock held)
    if (on) drop(l.without, l.out, name, exact); else drop(l.names, l.n, name, exact);
    if (allowed(l, name, exact) == on) return;
    if (on) { if (l.n < MAX_LIST) snprintf(l.names[l.n++], NAME, "%s", name); }
    else if (l.out < MAX_LIST) snprintf(l.without[l.out++], NAME, "%s", name);
}
static thread_local char player_name[NAME];   // the name tag of the player whose Random is drawn ("": none)
static const List &mine(bool miis) {   // (lock held)
    static const List everything = {};
    if (player_name[0]) {
        const Named *x = find_named(set, player_name, false);
        if (x && (miis ? x->has_m : x->has_f)) return miis ? x->m : x->f;
    }
    return player < 0 || player > 7 ? everything : (miis ? set.mii : set.fighter)[player];
}
// ---- stages ----------------------------------------------------------------------------------------------------------
// A stage of a draw: its ui_stage hash, form (0 Normal, 1 Battlefield, 2 Omega) and names. A list's entry is a stage's
// name ("Pac-Land": every form of it), a name with a form ("Pac-Land (Omega)"), its label ("pac_land"), "@Group" (a
// group of random_stage_groups.txt), "custom" (the stages mods add) or "all (Battlefield)" (every stage in one form).
struct StageRef { uint64_t h; int form; const char *name, *label; bool custom; char own[40]; };
static void stage_ref(uint64_t id, int form, StageRef &r) {
    static uint64_t hashes[VANILLA_STAGES], known[sizeof KNOWN_CUSTOM / sizeof *KNOWN_CUSTOM];
    if (!hashes[0]) {
        for (int i = 0; i < (int)VANILLA_STAGES; i++) hashes[i] = stage_hash(STAGES[i].label);
        for (int i = 0; i < (int)(sizeof known / sizeof *known); i++) known[i] = stage_hash(KNOWN_CUSTOM[i].label);
    }
    r.h = id & 0xFFFFFFFFFFull;
    r.form = form;
    r.custom = true;
    for (int i = 0; i < (int)VANILLA_STAGES; i++) if (hashes[i] == r.h) { r.name = STAGES[i].name; r.label = STAGES[i].label; r.custom = false; return; }
    for (int i = 0; i < (int)(sizeof known / sizeof *known); i++) if (known[i] == r.h) { r.name = KNOWN_CUSTOM[i].name; r.label = KNOWN_CUSTOM[i].label; return; }
    snprintf(r.own, sizeof r.own, "stage %010llx", (unsigned long long)r.h);
    r.name = r.label = r.own;
}
template <class L> static bool stage_allowed_(const L &l, const StageRef &s, int depth);
static int depth_guard(); static void depth_in(); static void depth_out();
static bool stage_name_is(const char *base, const StageRef &s) {
    if (!_stricmp(base, "all")) return true;
    if (!_stricmp(base, "custom")) return s.custom;
    if (base[0] == '@') {
        if (depth_guard() >= 6) return false;
        for (int i = 0; i < stage_groups.n; i++)
            if (same(stage_groups.g[i].name, base + 1, false)) { depth_in(); bool r = stage_allowed_(stage_groups.g[i].l, s, 0); depth_out(); return r; }
        return false;
    }
    if (same(base, s.name, false) || !_stricmp(base, s.label)) return true;
    if (!_strnicmp(base, "ui_stage_", 9) && !_stricmp(base + 9, s.label)) return true;
    return !_strnicmp(base, "stage ", 6) && strtoull(base + 6, 0, 16) == s.h;
}
static bool stage_matches(const char *entry, const StageRef &s) {
    if (stage_name_is(entry, s)) return true;   // (a name may have brackets of its own: "Yoshi's Island (Melee)")
    size_t n = strlen(entry);
    const char *open = n && entry[n - 1] == ')' ? strrchr(entry, '(') : 0;
    if (!open) return false;
    char form[NAME], base[NAME];
    snprintf(form, sizeof form, "%.*s", (int)(entry + n - 1 - open - 1), open + 1);
    int f = -1;
    for (int i = 0; i < 3; i++) if (!_stricmp(trim(form), FORMS[i])) f = i;
    if (!_stricmp(form, "Ω") || !_stricmp(form, "Omega form")) f = 2;
    if (!_stricmp(form, "Battlefield form") || !_stricmp(form, "BF")) f = 1;
    if (f < 0 || f != s.form) return false;
    snprintf(base, sizeof base, "%.*s", (int)(open - entry), entry);
    return stage_name_is(trim(base), s);
}
template <class L> static bool stage_allowed_(const L &l, const StageRef &s, int) {   // (lock held)
    for (int i = 0; i < l.out; i++) if (stage_matches(l.without[i], s)) return false;
    if (!l.only) return true;
    for (int i = 0; i < l.n; i++) if (stage_matches(l.names[i], s)) return true;
    return false;
}
// The stage list of a name tag (its own, else the "stages" line, else all of them).
static const List &stages_of(const char *who) {   // (lock held)
    static const List everything = {};
    if (who && who[0]) {
        const Named *x = find_named(set, who, false);
        if (x && x->has_s) return x->s;
    }
    return set.has_stages ? set.stages : everything;
}
static char css_name[8][NAME];   // each player's name tag when the character select was last seen
static thread_local int stage_depth;
static int depth_guard() { return stage_depth; }
static void depth_in() { stage_depth++; }
static void depth_out() { stage_depth--; }

static void mii_name(uint64_t rec, char out[NAME]) {
    wchar_t w[12];
    int n = 0;
    for (; n < 10; n++) {
        uint16_t ch = *(uint16_t *)(rec + REC_NAME + 2 * n);
        if (!ch) break;
        w[n] = ch;
    }
    int k = n ? WideCharToMultiByte(CP_UTF8, 0, w, n, out, NAME - 1, 0, 0) : 0;
    out[k > 0 ? k : 0] = 0;
}
// ---- calls into the game ---------------------------------------------------------------------------------------
// The arguments go in the caller's registers, which are put back after.
static uint64_t call(Ctx *c, uint64_t fn, uint64_t x0, uint64_t x1 = 0, uint64_t x2 = 0) {
    uint64_t keep[32];
    memcpy(keep, c->x, sizeof keep);
    c->x[0] = x0;
    c->x[1] = x1;
    c->x[2] = x2;
    api->call(c, fn);
    uint64_t r = c->x[0];
    memcpy(c->x, keep, sizeof keep);
    return r;
}
static bool is_mii(Ctx *c, uint64_t chara) {
    uint64_t p = u64_at(ROSTER);
    if (!p || none(chara)) return false;
    return call(c, 0x7103265E70ull, u64_at(p + 8) + 0x160, chara) & 1;
}
static uint32_t rnd() {
    static thread_local uint64_t s;
    if (!s) {
        LARGE_INTEGER q;
        QueryPerformanceCounter(&q);
        s = (uint64_t)q.QuadPart * 0x9E3779B97F4A7C15ull | 1;
    }
    s ^= s << 13; s ^= s >> 7; s ^= s << 17;
    return (uint32_t)(s >> 32);
}

// ---- the draws -----------------------------------------------------------------------------------------
struct Vec { uint64_t begin, end, cap; };
static void release(Ctx *c, Vec &v) { if (v.begin) call(c, 0x710392EB40ull, v.begin); v = {}; }

// A fighter's name, as the character select writes it (the label the game builds, then its text).
static void fighter_name(Ctx *c, uint64_t chara, char out[NAME]) {
    out[0] = 0;
    uint64_t texts = u64_at(GAME(0x710593BC60ull));
    if (texts) texts = u64_at(texts);
    if (!texts) return;
    uint64_t label[16] = {};   // +8: "nam_chr1_00_mario"
    call(c, 0x710230B520ull, (uint64_t)label, chara, 1);
    const uint16_t *t = (const uint16_t *)call(c, 0x71037A4450ull, texts, (uint64_t)label + 8);
    if (!t) return;
    wchar_t w[48];
    int n = 0;
    for (int i = 0; t[i] && i < 120 && n < 47; i++) {
        if (t[i] == 0xE) { i += 3 + t[i + 3] / 2; continue; }   // a formatting tag: group, type, bytes that follow
        w[n++] = t[i] < 32 ? L' ' : t[i];
    }
    int k = n ? WideCharToMultiByte(CP_UTF8, 0, w, n, out, NAME - 1, 0, 0) : 0;
    out[k > 0 ? k : 0] = 0;
}
static Vec whole_roster(Ctx *c) {   // every fighter Random has, in a list of our own
    Vec v = {};
    call(c, 0x71017AACC0ull, (uint64_t)&v);
    return v;
}

// The names to write in random_plus.ini, for whoever edits it. Once per start of the game.
static void write_names(Ctx *c) {
    static LONG done;
    uint64_t db = u64_at(MII_DB);
    if (db) db = u64_at(db + 8);
    if (!db || InterlockedExchange(&done, 1)) return;
    wchar_t path[MAX_PATH + 40];
    beside(path, L"your_miis.txt");
    if (FILE *h = _wfopen(path, L"wb")) {
        for (uint64_t r = u64_at(db + 0x50), e = u64_at(db + 0x58); r + REC <= e; r += REC) {
            char name[NAME];
            mii_name(r, name);
            fprintf(h, "%s\r\n", name);
        }
        fclose(h);
    }
    Vec v = whole_roster(c);
    int n = (int)((v.end - v.begin) / 8), named = 0;
    static char names[512][NAME];
    for (int i = 0; i < n && named < 512; i++) {
        fighter_name(c, u64_at(v.begin + 8ull * i), names[named]);
        if (names[named][0]) named++;
    }
    release(c, v);
    logf_("[random-plus] %d fighters in Random, %d with a name", n, named);
    if (!named) return;
    qsort(names, named, NAME, [](const void *a, const void *b) { return _stricmp((const char *)a, (const char *)b); });
    beside(path, L"your_fighters.txt");
    if (FILE *h = _wfopen(path, L"wb")) {
        for (int i = 0; i < named; i++) if (!i || strcmp(names[i], names[i - 1])) fprintf(h, "%s\r\n", names[i]);
        fclose(h);
    }
    AcquireSRWLockShared(&lock);
    for (int p = 0; p < 8; p++)
        for (int k = 0; k < set.fighter[p].n + set.fighter[p].out; k++) {
            const List &l = set.fighter[p];
            const char *want = k < l.n ? l.names[k] : l.without[k - l.n];
            if (want[0] == '@') {
                if (!group(want + 1)) logf_("[random-plus] p%d_fighters: no group is called \"%s\" (random_groups.txt)", p + 1, want + 1);
                continue;
            }
            bool found = false;
            for (int i = 0; i < named && !found; i++) found = same(want, names[i], false);
            if (!found) logf_("[random-plus] p%d_fighters: no fighter is called \"%s\"", p + 1, want);
        }
    ReleaseSRWLockShared(&lock);
}

static bool draw_mii(Ctx *c, uint64_t *chara) {
    uint64_t db = u64_at(MII_DB);
    if (db) db = u64_at(db + 8);
    if (!db) return false;
    struct M { uint32_t id; uint64_t chara; char name[NAME]; };
    static thread_local M m[MAX_MIIS];
    int n = 0, saved = 0;
    face = 0;
    AcquireSRWLockShared(&lock);
    const List &l = mine(true);
    for (uint64_t r = u64_at(db + 0x50), e = u64_at(db + 0x58); r + REC <= e; r += REC, saved++) {
        if (n == MAX_MIIS) continue;
        M &x = m[n];
        x.id = u32_at(r);
        x.chara = u64_at(r + REC_CHARA);
        mii_name(r, x.name);
        if (!face && set.face[0] && !strcmp(set.face, x.name)) face = x.id;
        if (x.id && !none(x.chara) && allowed(l, x.name, true)) n++;
    }
    bool spot = set.random_mii && allowed(l, RANDOM_MII, false);
    ReleaseSRWLockShared(&lock);
    if (!n && !spot) {
        if (verbose) logf_("[random-plus] player %d: no Mii allowed (%d saved)", player + 1, saved);
        return false;
    }
    int i = (int)(rnd() % (n + spot));
    if (spot && force_spot) i = n;
    uint64_t who;
    if (i == n) {
        static const uint64_t TYPE[3] = {0x13FDFDFB2Bull, 0x15D7061F77ull, 0x1257AB1D87ull};   // Brawler, Swordfighter, Gunner
        who = call(c, 0x71032631A0ull, u64_at(u64_at(u64_at(ROSTER) + 8) + 0x168), TYPE[rnd() % 3]);
    } else who = m[i].chara;
    if (!is_mii(c, who)) return false;
    on_the_spot = i == n;
    picked = on_the_spot ? face : m[i].id;
    is_picked = true;
    *chara = who;
    if (verbose) logf_("[random-plus] player %d: Mii, second draw: \"%s\" (%d saved Miis of %d allowed%s)", player + 1,
        on_the_spot ? RANDOM_MII : m[i].name, n, saved, spot ? ", and Random Mii" : "");
    return true;
}
// The game takes a random entry out of the list of fighters left (c->x[0]: {begin, end, capacity} of ids).
static void pop_(Ctx *c, void *) {
    uint64_t from = c->x[30], v = c->x[0];
    bool ours = in_smash && (from == 0x7101A0D608ull || from == 0x7101A0D9D4ull);
    is_picked = on_the_spot = false;
    if (!ours) { orig_pop(c); return; }
    AcquireSRWLockShared(&lock);
    bool on = set.miis;
    const List &l = mine(false);
    bool filtered = l.only || l.out;
    ReleaseSRWLockShared(&lock);

    // The fighters this player allows, among those not drawn yet; if they all were, among the whole roster.
    uint64_t can[1024];
    int n = 0;
    auto keep = [&](uint64_t b, uint64_t e) {
        for (; b != e && n < 1024; b += 8) {
            char name[NAME];
            uint64_t id = u64_at(b);
            if (filtered) {
                fighter_name(c, id, name);
                AcquireSRWLockShared(&lock);
                bool yes = allowed(mine(false), name, false);
                ReleaseSRWLockShared(&lock);
                if (!yes) continue;
            }
            can[n++] = id;
        }
    };
    keep(u64_at(v), u64_at(v + 8));
    if (!n && filtered) {
        Vec all = whole_roster(c);
        keep(all.begin, all.end);
        release(c, all);
    }
    // Step 1: Mii is one more candidate, as likely as any single fighter.
    if (on && (force_mii || rnd() % (n + 1) == 0)) {
        uint64_t chara;
        if (draw_mii(c, &chara)) { c->x[0] = chara; return; }   // step 2
    }
    if (!n || !filtered) {   // (nothing allowed at all: any fighter)
        if (verbose) logf_("[random-plus] player %d: a fighter, out of %s", player + 1, filtered ? "all: this player allows none" : "all");
        orig_pop(c);
        return;
    }
    uint64_t chara = can[rnd() % n];
    for (uint64_t b = u64_at(v), e = u64_at(v + 8); b != e; b += 8)   // take it out of the list, as the game does
        if (u64_at(b) == chara) { u64_at(b) = u64_at(e - 8); u64_at(v + 8) = e - 8; break; }
    if (verbose) {
        char name[NAME];
        fighter_name(c, chara, name);
        logf_("[random-plus] player %d: %s, out of %d allowed", player + 1, name, n);
    }
    c->x[0] = chara;
}
static void ids_(Ctx *c, void *) {   // the saved Miis of the drawn type: only the one picked
    uint64_t out = c->x[0], from = c->x[30];
    orig_ids(c);
    if (from != 0x7101A0D82Cull || !is_picked) return;
    uint64_t b = u64_at(out);
    if (!b || b == u64_at(out + 8)) {   // (no saved Mii of that type)
        release(c, *(Vec *)out);
        b = call(c, 0x710392E290ull, 0x10, 0x10);
        if (!b) return;
        u64_at(out) = b;
        u64_at(out + 0x10) = b + 0x10;
    }
    u32_at(b) = picked;   // (0 is no saved Mii's: the game then copies its default Mii)
    u64_at(out + 8) = b + 4;
}
// Random Mii's own face, when random_mii_face names no saved Mii: a plain Mii, man or woman, called "Random Mii".
// (The game's record for "no such Mii" holds no valid Mii, and one like that crashes the match.)
static void plain_mii(uint64_t setup) {
    uint32_t hash = 0x811C9DC5u;
    uint16_t *name = (uint16_t *)(setup + 0x40);
    int n = 0;
    for (; RANDOM_MII[n]; n++) { name[n] = RANDOM_MII[n]; hash = hash * 0x89 ^ name[n]; }
    name[n] = 0;
    u32_at(setup + 0x3C) = n;
    u32_at(setup + 0x38) = hash;
    u64_at(setup + 0x68) = 0;
    *(uint8_t *)(setup + 0x68) = (uint8_t)(rnd() % 11);   // voice, and its pitch: the usual one
    *(uint8_t *)(setup + 0x69) = 0x25;
    // The system's Mii (CharInfo, 0x58 bytes): id, name, then a byte per part (tools/miis.py lists them)
    uint8_t *m = (uint8_t *)(setup + 0x70);
    memset(m, 0, 0x58);
    m[0] = 0x52; m[1] = 0x50; m[6] = 0x40; m[8] = 0x80;
    memcpy(m + 0x10, name, 2 * n);
    static const uint8_t PARTS[2][49] = {   // font, colour, gender, height, build, type, region, face 4, hair 3, eye 7, brow 7, nose 3, mouth 5, beard 5, glasses 4, mole 4
        {0, 0, 0, 64, 64, 0, 0,  0, 0, 0, 0,  33, 1, 0,  2, 0, 4, 3, 4, 2, 12,  6, 1, 4, 3, 6, 2, 10,  1, 4, 9,  23, 0, 4, 3, 13,  0, 0, 0, 4, 10,  0, 0, 4, 10,  0, 4, 2, 20},
        {0, 0, 1, 64, 64, 0, 0,  0, 0, 0, 0,  12, 1, 0,  4, 0, 4, 3, 3, 2, 12,  0, 1, 4, 3, 6, 2, 10,  1, 4, 9,   1, 0, 4, 3, 13,  0, 0, 0, 4, 10,  0, 0, 4, 10,  0, 4, 2, 20} };
    memcpy(m + 0x26, PARTS[rnd() & 1], sizeof PARTS[0]);
    m[0x27] = (uint8_t)(rnd() % 12);   // favourite colour
}
// A player's setup after a draw: outfit +0x58, hat +0x60, special moves +0x6A (4, 0 to 2 each), the Mii itself +0x70.
static void dress(Ctx *c, uint64_t setup, uint64_t chara, bool plain) {
    if (plain) plain_mii(setup);
    Vec hats = {}, outfits = {};   // the lists of the game's own Mii editor: unlocked, and right for the type and body
    call(c, 0x71032769F0ull, (uint64_t)&outfits, chara, setup + 0x70);
    call(c, 0x7103275200ull, (uint64_t)&hats, setup + 0x70);
    int no = (int)((outfits.end - outfits.begin) / 8), nh = (int)((hats.end - hats.begin) / 8);
    if (no) u64_at(setup + 0x58) = u64_at(outfits.begin + 8ull * (rnd() % no));
    if (nh) u64_at(setup + 0x60) = u64_at(hats.begin + 8ull * (rnd() % nh));
    uint8_t *moves = (uint8_t *)(setup + 0x6A);
    for (int i = 0; i < 4; i++) moves[i] = (uint8_t)(rnd() % 3);
    if (verbose) logf_("[random-plus] player %d: Random Mii, type %llx, outfit %llx of %d, hat %llx of %d, moves %d%d%d%d", player + 1,
        (unsigned long long)chara, (unsigned long long)u64_at(setup + 0x58), no, (unsigned long long)u64_at(setup + 0x60), nh,
        moves[0] + 1, moves[1] + 1, moves[2] + 1, moves[3] + 1);
    release(c, hats);
    release(c, outfits);
}

// ---- name tags -----------------------------------------------------------------------------------------------------
// A panel keeps the name tag picked as an index (+0x394; 1 to 59, 0 or -1: none) into the save's table of name tags:
// [[[[[0x7105314510]] + 0x58]]] + index * 0xF7D8, in use when its first byte is not 0, the name (UTF-16) at +0xC.
static volatile uint64_t screen;   // the character select's screen object, while it stands
static void name_of(int who, char out[NAME]) {
    out[0] = 0;
    uint64_t s = screen;
    if (!s || who < 0 || who > 7) return;
    for (uint64_t p = u64_at(s + 0x250), e = u64_at(s + 0x258); p < e; p += 16) {
        uint64_t panel = u64_at(p + 8);
        if (!panel || (int)u32_at(panel + 0x150) != who) continue;
        int idx = (int)u32_at(panel + 0x394);
        if (idx < 1 || idx >= 0x3C) return;
        uint64_t t = u64_at(GAME(0x7105314510ull));
        if (t) t = u64_at(t);
        if (!t || *(uint8_t *)t) return;
        uint64_t b = u64_at(t + 0x58);
        b = b ? u64_at(b) : 0;
        b = b ? u64_at(b) : 0;
        if (!b) return;
        uint64_t entry = b + (uint64_t)idx * 0xF7D8;
        if (!*(uint8_t *)entry) return;
        wchar_t w[12];
        int n = 0;
        for (; n < 11; n++) { w[n] = *(uint16_t *)(entry + 0xC + 2 * n); if (!w[n]) break; }
        int k = n ? WideCharToMultiByte(CP_UTF8, 0, w, n, out, NAME - 1, 0, 0) : 0;
        out[k > 0 ? k : 0] = 0;
        return;
    }
}

// ---- the stage select's Random -----------------------------------------------------------------------------------
// When Random is picked on the stage select, the game (f_7101b3a6d0) has 0x7101796250 fill three shuffled lists of
// the stages it may land on, one per form: x0 + 8 / + 0x20 / + 0x38 = {begin, end, capacity} of ui_stage ids
// (0x69 << 56 | its place in ui_stage_db << 40 | hash40), and draws from them, its music too. Here those lists keep
// only the stages of player 1's list (their name tag's, else the "stages" line); a form left with none stays whole.
static HookOrig orig_stage_lists;
static void stage_lists_(Ctx *c, void *) {
    uint64_t s = c->x[0];
    orig_stage_lists(c);
    char who[NAME];
    snprintf(who, NAME, "%s", css_name[0]);
    char said[200];
    int n = 0;
    AcquireSRWLockShared(&lock);
    const List &l = stages_of(who);
    if (l.only || l.out) {
        static uint64_t keep[1024];
        for (int f = 0; f < 3; f++) {
            uint64_t *b = (uint64_t *)u64_at(s + 8 + 0x18ull * f), *e = (uint64_t *)u64_at(s + 0x10 + 0x18ull * f);
            if (!b || e <= b || e - b > 1024) continue;
            int k = 0;
            for (uint64_t *q = b; q < e; q++) {
                StageRef r;
                stage_ref(*q, f, r);
                if (stage_allowed_(l, r, 0)) keep[k++] = *q;
            }
            n += snprintf(said + n, sizeof said - n, "%s%s %d of %d", n ? ", " : "", FORMS[f], k ? k : (int)(e - b), (int)(e - b));
            if (!k) { n += snprintf(said + n, sizeof said - n, " (none allowed: all kept)"); continue; }
            if (verbose) {   // what stays, and which of the game's own stages were never in the list
                char w[3000];
                int m = snprintf(w, sizeof w, "[random-plus] %s keeps:", FORMS[f]);
                for (int i = 0; i < k; i++) { StageRef r; stage_ref(keep[i], f, r); m += snprintf(w + m, sizeof w - m, " %s,", r.name); }
                m += snprintf(w + m, sizeof w - m, " | not offered by the game:");
                for (const StageName &v : STAGES) {
                    uint64_t h = stage_hash(v.label);
                    bool in = false;
                    for (uint64_t *q = b; q < e; q++) in |= (*q & 0xFFFFFFFFFFull) == h;
                    if (!in && m < (int)sizeof w - 60) m += snprintf(w + m, sizeof w - m, " %s,", v.name);
                }
                api->log(w);
            }
            memcpy(b, keep, 8ull * k);
            u64_at(s + 0x10 + 0x18ull * f) = (uint64_t)(b + k);
        }
    }
    ReleaseSRWLockShared(&lock);
    if (n) logf_("[random-plus] stage Random (%s): %s", who[0] ? who : "the stages line", said);
}

// ---- arenas: a stage per match, from the lists -------------------------------------------------------------------------
// In an online Battle Arena every PC holds a record per player with that player's stage choice, and the host's PC picks
// one of them before each match (0x71016FCA10) and tells everyone (0x71016F86D0). Two things are added:
//   each player's own PC: while their choice is Random and they have a stage list, it puts a stage drawn from that list
//     in their record, a new one after every match, sent the way the game sends a changed choice;
//   the host's PC: whose record counts, by "arena_picker": rotation (the player who has waited longest to pick), loser
//     (who lost the last match; if they left the ring, the player who came in), random, or game (the game's own way).
// Only the host needs the mod for the picker; a player without the mod or without a list gives an ordinary Random.
// The arena's object, S = root + 0xA010: 16 players S + 8 + 0x78 * i {+0 id, +0x30 name, +0x70 wins}; their records
// S + 0x788 + 0x1350 * i, the choice at + 0xFC8 {+0 chosen, +8 stage, +0x10 form, +0x18 music}; + 0x17F98 a fixed stage.
// root + 0x9FF8 this PC's player (+ 0x9FF0 the host), + 0x26A90 bit 1 "my choice changed" (0x71016E5170 copies 0x710530A7B8 and sends it).
#define CHOICE GAME(0x710530A7B8ull)
static const uint64_t DIRTY = 0x26A90, RANDOM_STAGE = 0xF1F1E484Cull;
static HookOrig orig_arena_own, orig_arena_step, orig_arena_pick, orig_arena_set;
static bool arena_random, arena_due;   // my choice is Random; a new stage is to be sent
static uint64_t arena_last;             // the stage played last (id ^ form)
static struct { uint64_t id; uint32_t wins, picked; bool played; } arena_p[16];   // (host) as of the last match
static uint32_t arena_matches;
static bool in_arena(uint64_t root) { return u32_at(root + 0x269C0) - 7u <= 1; }   // (the session's kind: 7, 8 arenas; 1 Quickplay)
static bool random_id(uint64_t id) { return (id & 0xFFFFFFFFFFull) == RANDOM_STAGE; }
static uint32_t arena_rand() { static uint64_t x; if (!x) { LARGE_INTEGER t; QueryPerformanceCounter(&t); x = t.QuadPart * 0x9E3779B97F4A7C15ull | 1; } x ^= x << 13; x ^= x >> 7; x ^= x << 17; return (uint32_t)(x >> 32); }
static uint64_t arena_call(Ctx *c, uint64_t f, uint64_t x0, uint64_t x1 = 0, uint64_t x2 = 0) {
    Ctx keep = *c;   // (called on the thread's own context, which holds more than Ctx shows)
    c->x[0] = x0; c->x[1] = x1; c->x[2] = x2;
    api->call(c, f);
    uint64_t r = c->x[0];
    *c = keep;
    return r;
}
static void arena_player_name(uint64_t p, char out[NAME]) {
    out[0] = 0;
    int n = 0;
    while (n < 12 && ((uint16_t *)(p + 0x30))[n]) n++;
    if (n) n = WideCharToMultiByte(CP_UTF8, 0, (wchar_t *)(p + 0x30), n, out, NAME - 1, 0, 0);
    out[n > 0 ? n : 0] = 0;
}
// A stage of my list: its id, form and name; false when I have no list (or it allows nothing).
static bool arena_draw(Ctx *c, uint64_t root, uint64_t *id, int *form, char said[160]) {
    char who[NAME] = "";
    uint64_t me = u64_at(root + 0x9FF8);
    for (int i = 0; me && i < 16; i++) if (u64_at(root + 0xA018 + 0x78ull * i) == me) arena_player_name(root + 0xA018 + 0x78ull * i, who);
    static uint16_t can[VANILLA_STAGES * 3];
    int n = 0;
    AcquireSRWLockShared(&lock);
    if (set.arena_name[0]) snprintf(who, NAME, "%s", set.arena_name);
    const List &l = stages_of(who);
    if (l.only || l.out)
        for (int i = 0; i < (int)VANILLA_STAGES; i++)
            for (int f = 0; f < (i < 4 ? 1 : 3); f++) {   // (Battlefield's sizes and Final Destination have the one form)
                StageRef r;
                stage_ref(stage_hash(STAGES[i].label), f, r);
                if (stage_allowed_(l, r, 0)) can[n++] = (uint16_t)(i * 3 + f);
            }
    ReleaseSRWLockShared(&lock);
    if (!n) return false;
    uint64_t db = u64_at(u64_at(u64_at(u64_at(ROSTER) + 8) + 0x178) + 8);
    for (int tries = 0; tries < 40; tries++) {
        int k = can[arena_rand() % n];
        uint64_t h = stage_hash(STAGES[k / 3].label), v = arena_call(c, 0x71032B23E0ull, db, h);
        if (v >> 56 != 0x69 || (v & 0xFFFFFFFFFFull) != h) continue;   // (not in this game's data)
        if (n > 1 && tries < 30 && (v ^ (uint64_t)(k % 3) << 60) == arena_last) continue;   // (not the same twice in a row)
        *id = v;
        *form = k % 3;
        snprintf(said, 160, "%s: %s%s%s, one of %d", who[0] ? who : "the stages line", STAGES[k / 3].name, k % 3 ? " " : "", k % 3 ? FORMS[k % 3] : "", n);
        return true;
    }
    return false;
}
static void arena_own_(Ctx *c, void *) {   // joining: the game makes my record
    uint64_t root = c->x[0];
    orig_arena_own(c);
    if (!in_arena(root)) return;
    read_settings();
    arena_random = random_id(u64_at(CHOICE));
    if (verbose) logf_("[random-plus] arena: joined, my choice is %s", arena_random ? "Random" : "a stage");
    arena_due = true;
    memset(arena_p, 0, sizeof arena_p);
    arena_matches = 0;
}
static void rule_forget();
static void arena_set_(Ctx *c, void *) {   // the match's stage is set, on every PC: a new one is due for the next match
    uint64_t root = c->x[0] - 0xA010;
    orig_arena_set(c);
    if (!in_arena(root)) return;
    rule_forget();   // (the lobby's screen goes; it writes its texts again when it is back)
    arena_due = true;
    arena_last = u64_at(CHOICE + 8) ^ (uint64_t)(u32_at(CHOICE + 0x10) % 3) << 60;
    StageRef r;
    stage_ref(u64_at(CHOICE + 8), (int)(u32_at(CHOICE + 0x10) % 3), r);
    logf_("[random-plus] arena: the match is on %s %s", r.name, FORMS[r.form]);
}

// The picker's rule in the game: the lobby's Rules window (Y) shows it to the host after "Stage", and L / R change it.
// The window's text boxes are told by their names in the layout (+0xB0); a pane's parent is +0x18, its opacity +0x59. The
// window stays in memory when closed, with the pane "anim_POP_00" above its texts at opacity 0.
// A controller as the game reads it (0x7103667210, a GameCube one 0x7103668890): held +8, held before +0xC, those bits.
enum { HELD_L = 0x500, HELD_R = 0xA00 };   // (L or ZL, R or ZR)
static const struct { const char *key; const wchar_t *shown; } RULES[4] = {{"game", 0}, {"rotation", L"Take turns"}, {"loser", L"Loser picks"}, {"random", L"Random player"}};
static const int RULE_OF[4] = {PICK_GAME, PICK_ROTATION, PICK_LOSER, PICK_RANDOM};
struct RuleBox { uint64_t at; bool stale; wchar_t was[48]; };   // what the game wrote there
static RuleBox rule_head, rule_value;
static bool rule_shown, rule_writing;
static volatile LONG rule_open, rule_left, rule_right;
static HookOrig orig_pad, orig_pad_gc;
static void pad_read(uint64_t p) {
    if (!rule_open) return;
    uint32_t fresh = u32_at(p + 8) & ~u32_at(p + 0xC);
    if (fresh & HELD_L) InterlockedIncrement(&rule_left);
    if (fresh & HELD_R) InterlockedIncrement(&rule_right);
}
static void pad_(Ctx *c, void *) { uint64_t p = c->x[0]; orig_pad(c); pad_read(p); }
static void pad_gc_(Ctx *c, void *) { uint64_t p = c->x[0]; orig_pad_gc(c); pad_read(p); }
static void rule_text(uint64_t box, uint64_t text, uint32_t n) {   // the game writes a text box
    const char *name = (const char *)(box + 0xB0);
    if (rule_writing || !text) return;
    RuleBox *b = !strncmp(name, "txt_sub_hd_00", 24) ? &rule_head : !strncmp(name, "set_txt_sub_hd_00", 24) ? &rule_value : 0;
    if (!b) return;
    if (n > 47) n = 47;
    b->at = box;
    b->stale = true;
    memcpy(b->was, (void *)text, 2 * n);
    b->was[n] = 0;
}
static bool rule_box_ok(const RuleBox &b, const char *name) { return b.at && !strncmp((const char *)(b.at + 0xB0), name, 24); }
static bool window_open(uint64_t pane) {
    bool window = false;
    for (int i = 0; i < 12 && pane; i++, pane = u64_at(pane + 0x18)) {
        if (!(*(uint8_t *)(pane + 0x58) & 1) || *(uint8_t *)(pane + 0x59) < 0x80) return false;
        window |= !strncmp((const char *)(pane + 0xB0), "anim_POP_00", 24);
    }
    return window;
}
static void rule_write(Ctx *c, RuleBox &b, const wchar_t *t) {
    uint64_t x3 = c->x[3];
    c->x[3] = 0;
    rule_writing = true;
    arena_call(c, 0x71037A2270ull, b.at, (uint64_t)t, wcslen(t));
    rule_writing = false;
    c->x[3] = x3;
    b.stale = false;
}
static void rule_forget() { rule_open = 0; rule_head.at = rule_value.at = 0; rule_shown = false; }
// A text box goes (the lobby's screen is unloaded for "Change Fighter" too, with the arena still on): don't look at it again.
static HookOrig orig_box_gone, orig_box_free;
static void box_gone(uint64_t b) { if (b && (b == rule_head.at || b == rule_value.at)) rule_forget(); }
static void box_gone_(Ctx *c, void *) { box_gone(c->x[0]); orig_box_gone(c); }
static void box_free_(Ctx *c, void *) { box_gone(c->x[0]); orig_box_free(c); }
static void rule_menu(Ctx *c, uint64_t root) {
    uint64_t me = u64_at(root + 0x9FF8);
    // Not the host's to choose: a guest, or an arena whose rules fix the stage.
    bool mine = set.menu && me && me == u64_at(root + 0x9FF0) && !*(uint8_t *)(root + 0xA010 + 0x17F98);
    if (!rule_box_ok(rule_head, "txt_sub_hd_00") || !rule_box_ok(rule_value, "set_txt_sub_hd_00")) { rule_forget(); return; }
    if (!mine) {
        if (rule_shown) { rule_write(c, rule_head, rule_head.was); rule_write(c, rule_value, rule_value.was); }
        rule_shown = false;
        rule_open = 0;
        return;
    }
    bool open = window_open(rule_value.at);
    if (open && !rule_open) { rule_left = rule_right = 0; read_settings(); rule_head.stale = true; }
    rule_open = open;
    int by = open ? (int)(InterlockedExchange(&rule_right, 0) - InterlockedExchange(&rule_left, 0)) : 0, k = 0;
    AcquireSRWLockExclusive(&lock);
    while (k < 3 && RULE_OF[k] != set.arena_pick) k++;
    if (by) set.arena_pick = RULE_OF[k = ((k + by) % 4 + 4) % 4];
    ReleaseSRWLockExclusive(&lock);
    if (by) {
        bool ok = save_line("arena_picker", 0, RULES[k].key);
        logf_("[random-plus] arena: the stage picker is now %s%s", RULES[k].key, ok ? "" : " (random_plus.ini could not be written)");
    }
    if (!by && !rule_head.stale && !rule_value.stale) return;
    wchar_t t[80];
    swprintf(t, 80, L"L/R  %ls", rule_head.was);
    rule_write(c, rule_head, t);
    rule_write(c, rule_value, RULES[k].shown ? RULES[k].shown : rule_value.was);   // (game: as the game has it)
    rule_shown = true;
}
static void arena_step_(Ctx *c, void *) {
    uint64_t s = c->x[0], root = s - 0xA010;
    if (!in_arena(root)) { rule_forget(); orig_arena_step(c); return; }
    rule_menu(c, root);
    uint64_t &dirty = u64_at(root + DIRTY);
    if (dirty & 2) {   // the player changed their choice themselves: theirs, or Random again
        arena_random = random_id(u64_at(CHOICE));
        arena_due = arena_random;
        orig_arena_step(c);
        return;
    }
    static uint32_t wait;   // (a try every so often: the settings are files)
    if (!arena_due || !arena_random || GetTickCount() - wait < 1000) { orig_arena_step(c); return; }
    wait = GetTickCount();
    read_settings();
    uint64_t id;
    int form;
    char said[160];
    if (!arena_draw(c, root, &id, &form, said)) { arena_due = false; orig_arena_step(c); return; }
    uint64_t music = arena_call(c, 0x7103381340ull, id, 0), keep[4];
    memcpy(keep, (void *)CHOICE, sizeof keep);
    u64_at(CHOICE) = u64_at(CHOICE + 8) = id;
    u32_at(CHOICE + 0x10) = form;
    if (music >> 56 == 0xD9) u64_at(CHOICE + 0x18) = music;
    dirty |= 2;
    orig_arena_step(c);
    bool sent = !(dirty & 2);
    dirty &= ~2ull;
    memcpy((void *)CHOICE, keep, sizeof keep);
    if (sent) { arena_due = false; logf_("[random-plus] arena: my stage for the next match (%s)", said); }
}
static void arena_pick_(Ctx *c, void *) {   // the host's PC: x0 = S, x1 = which of the match's stages (0 the first)
    uint64_t s = c->x[0], root = s - 0xA010;
    if (!in_arena(root) || (uint32_t)c->x[1] || *(uint8_t *)(s + 0x17F98)) { orig_arena_pick(c); return; }
    read_settings();
    AcquireSRWLockShared(&lock);
    int rule = set.arena_pick;
    ReleaseSRWLockShared(&lock);
    int in[16], n = 0, by = -1;
    uint64_t mine = arena_call(c, 0x7101686610ull, root) & 0xFF;
    for (int i = 0; i < 16; i++) {
        uint64_t id = u64_at(s + 8 + 0x78ull * i);
        if (arena_p[i].id != id) { memset(&arena_p[i], 0, sizeof arena_p[i]); arena_p[i].id = id; arena_p[i].wins = u32_at(s + 0x78 + 0x78ull * i); }
        if (!id) continue;
        uint64_t station = arena_call(c, 0x71016EA290ull, s, i) & 0xFF;
        if (arena_call(c, 0x710168EB40ull, root, mine, station) & 1) in[n++] = i;
    }
    if (rule == PICK_GAME || !n) { orig_arena_pick(c); return; }
    const char *why = "random";
    if (rule == PICK_LOSER) {
        int lost[16], k = 0, fresh[16], m = 0, winners = 0;
        for (int i = 0; i < 16; i++) winners += arena_p[i].played && u32_at(s + 0x78 + 0x78ull * i) > arena_p[i].wins;
        for (int j = 0; j < n; j++) {
            if (!arena_p[in[j]].played) fresh[m++] = in[j];
            else if (winners && u32_at(s + 0x78 + 0x78ull * in[j]) <= arena_p[in[j]].wins) lost[k++] = in[j];
        }
        if (k) { by = lost[arena_rand() % k]; why = "lost the last match"; }
        else if (m && m < n) { by = fresh[arena_rand() % m]; why = "new in the ring"; }
    } else if (rule == PICK_ROTATION) {
        for (int j = 0; j < n; j++) if (by < 0 || arena_p[in[j]].picked < arena_p[by].picked) by = in[j];
        why = "their turn";
    }
    if (by < 0) by = in[arena_rand() % n];
    arena_matches++;
    for (int i = 0; i < 16; i++) { arena_p[i].played = false; arena_p[i].wins = u32_at(s + 0x78 + 0x78ull * i); }
    for (int j = 0; j < n; j++) arena_p[in[j]].played = true;
    arena_p[by].picked = arena_matches;
    // Every record of the ring shows the picker's choice while the game picks; then each gets its own back.
    uint8_t keep[16][0x20], theirs[0x20];
    uint64_t at = s + 0x788 + 0xFC8;
    memcpy(theirs, (void *)(at + 0x1350ull * by), 0x20);
    for (int j = 0; j < n; j++) { memcpy(keep[j], (void *)(at + 0x1350ull * in[j]), 0x20); memcpy((void *)(at + 0x1350ull * in[j]), theirs, 0x20); }
    orig_arena_pick(c);
    for (int j = 0; j < n; j++) memcpy((void *)(at + 0x1350ull * in[j]), keep[j], 0x20);
    char who[NAME];
    arena_player_name(s + 8 + 0x78ull * by, who);
    StageRef r;
    stage_ref(u64_at(s + 0x18058), (int)u32_at(s + 0x18060), r);
    logf_("[random-plus] arena match %u: %s picks (%s, of %d): %s %s%s", arena_matches, who, why, n, r.name, FORMS[r.form < 3u ? r.form : 0], random_id(*(uint64_t *)theirs) ? ", Random" : "");
}

// ---- whose Random, and where we are ----------------------------------------------------------------------------
static void panel_(Ctx *c, void *) {
    int was = panel_player;
    uint64_t p = u64_at(c->x[1] + 8);
    panel_player = p ? (int)u32_at(p + 0x150) : -1;
    orig_panel(c);
    panel_player = was;
}
static void resolve_(Ctx *c, void *) {
    uint64_t from = c->x[30];
    if (verbose && in_smash) logf_("[random-plus] Random resolved from %llx", (unsigned long long)from);
    if (in_smash) write_names(c);
    uint64_t setup = c->x[0];
    is_picked = on_the_spot = false;
    switch (from) {   // the four places that draw: where each keeps the player's number
        case 0x7101A1CE20ull: player = panel_player; break;      // Random picked on a panel
        case 0x7101833FA8ull: player = (int)c->x[24]; break;
        case 0x7101835E24ull: player = (int)c->x[23]; break;     // "Ready to fight" confirmed
        case 0x7101836AC8ull: player = (int)c->x[21]; break;
        default: player = -1;
    }
    name_of(player, player_name);
    if (verbose && player_name[0]) logf_("[random-plus] player %d is %s", player + 1, player_name);
    orig_resolve(c);
    if (on_the_spot) dress(c, setup, u64_at(setup + 0x18), !face);
    is_picked = on_the_spot = false;
    player = -1;
    player_name[0] = 0;
}

// ---- the menu: each player's Random, on the fighters' own tiles --------------------------------------------------
// X with a token in hand opens it, for the player that token belongs to (a CPU's too). Fighters left out of their
// Random go dark. A: the fighter pointed at, in or out; Y: all of them; on a Mii's tile, L / R go through the Miis of
// that type (and Random Mii). X or B: done, saved in random_plus.ini. The title bar says what is pointed at.
//
// The game's screen object: hands +0x238..+0x240 ({.., hand} each), players +0x250 ({.., panel} each), tiles
// [+0xDD0] = {begin, end} of 0xB0 bytes: id +0, its layout part +0x20, its box +0x48 (left, right, bottom, top).
// A hand: its pad [[+0x10] + 8], its place [[+0x20] + 0x100] + 0x60, the player whose token it holds +0x30 (-1: none), in use +0x36.
// A pad: a word per action (2: just pressed), those below. All of them read as "not pressed" while the menu is open.
enum { PAD_A = 0x1A8, PAD_B = 0x1AC, PAD_Y = 0x1B4, PAD_L = 0x1B8, PAD_R = 0x1BC, PAD_X = 0x1E4, PAD_FROM = 0x1A8, PAD_TO = 0x238 };
static const uint64_t TILE = 0xB0, SET_TEXT = 0x71037A2270ull, PLAY = 0x7103778300ull;
struct Menu {
    bool open, mii_here, pointed_moved;        // pointed_moved: the hand moved to another tile since L / R
    uint64_t hand, tiles, pointed, miis_of;   // whose hand; the tiles' list; the tile pointed at; the type whose Miis are listed
    int who, shown, count, at, group;          // group: the one L / R points at (-1: All)
    char name[NAME];                           // the player's name tag ("": none)
    List *fighters, *miis;                     // the lists edited: the name tag's, or the player's
    ULONGLONG hint_until;
    struct One { char name[NAME]; } mii[MAX_MIIS + 1];   // the Miis of the tile pointed at
};
static Menu menu;                            // (the screen's thread only)
static uint64_t title;                       // the title bar's text box
static wchar_t title_was[128], title_now[160];
static bool title_stale, our_text;
static uint64_t letting_go;                  // the hand that just closed the menu: its buttons stay ours until all are let go

static void play(Ctx *c, uint64_t part, const char *animation) {
    uint64_t v[16];
    memcpy(v, c->v, sizeof v);
    c->v[0].d[0] = c->v[0].d[1] = 0;
    *(float *)&c->v[0] = 1.0f;
    if (part) call(c, PLAY, part, (uint64_t)animation);
    memcpy(c->v, v, sizeof v);
}
static void write_title(Ctx *c, const wchar_t *t) {
    if (!title) return;
    our_text = true;
    call(c, SET_TEXT, title, (uint64_t)t, wcslen(t));
    our_text = false;
}
static void pane_(Ctx *c, void *) {   // the title bar is made: remember its text box
    uint64_t out = c->x[8], from = c->x[30];
    orig_pane(c);
    if (from != 0x7101A24528ull) return;
    uint64_t p = u64_at(out + 8);
    title = p ? u64_at(p + 0x10) : 0;
    title_was[0] = 0;
}
static void text_(Ctx *c, void *) {   // what the game writes there, to put it back
    rule_text(c->x[0], c->x[1], (uint32_t)c->x[2]);
    if (title && c->x[0] == title && !our_text && c->x[1]) {
        size_t n = (uint32_t)c->x[2];
        if (n > 127) n = 127;
        memcpy(title_was, (void *)c->x[1], 2 * n);
        title_was[n] = 0;
        title_stale = true;
    }
    orig_text(c);
}

static void list_miis(uint64_t type) {
    menu.miis_of = type;
    menu.count = menu.at = 0;
    if (set.random_mii) strcpy(menu.mii[menu.count++].name, RANDOM_MII);
    uint64_t db = u64_at(MII_DB);
    if (db) db = u64_at(db + 8);
    if (!db) return;
    for (uint64_t r = u64_at(db + 0x50), e = u64_at(db + 0x58); r + REC <= e && menu.count < MAX_MIIS; r += REC) {
        if (!u32_at(r) || (u64_at(r + REC_CHARA) ^ type) & 0xFFFFFFFFFFull) continue;
        char name[NAME];
        mii_name(r, name);
        int i = 0;   // (Miis with the same name go together)
        while (i < menu.count && strcmp(menu.mii[i].name, name)) i++;
        if (i == menu.count) strcpy(menu.mii[menu.count++].name, name);
    }
}
static bool mii_on(const char *name) { return allowed(*menu.miis, name, strcmp(name, RANDOM_MII) != 0); }
static bool tile_on(Ctx *c, uint64_t tile) {
    uint64_t id = u64_at(tile);
    if (none(id) || !((id ^ 0x0FD5F7FA78ull) & 0xFFFFFFFFFFull)) return true;   // Random's own tile
    if (is_mii(c, id)) {
        uint64_t was = menu.miis_of;
        int at = menu.at;
        list_miis(id);
        bool any = false;
        for (int i = 0; i < menu.count && !any; i++) any = mii_on(menu.mii[i].name);
        if (was) { list_miis(was); menu.at = at; } else menu.miis_of = 0;
        return any && set.miis;
    }
    char name[NAME];
    fighter_name(c, id, name);
    return !name[0] || allowed(*menu.fighters, name, false);
}
static void shade(Ctx *c, bool lit) {   // every tile as this player's Random has it; lit: all as the game has them
    if (!menu.tiles) return;
    for (uint64_t t = u64_at(menu.tiles), e = u64_at(menu.tiles + 8); t != e; t += TILE)
        play(c, u64_at(t + 0x20), lit || tile_on(c, t) ? "black_off" : "black_on");
}
static void close_menu(Ctx *c, bool here) {   // here: its screen still stands
    if (!menu.open) return;
    if (here) { shade(c, true); write_title(c, title_was); }
    menu.open = false;
    char kf[NAME + 16], km[NAME + 16];
    if (menu.name[0]) { snprintf(kf, sizeof kf, "%s.fighters", menu.name); snprintf(km, sizeof km, "%s.miis", menu.name); }
    else { snprintf(kf, sizeof kf, "p%d_fighters", menu.who + 1); snprintf(km, sizeof km, "p%d_miis", menu.who + 1); }
    bool ok = save_list(kf, *menu.fighters) && save_list(km, *menu.miis);
    if (!ok) logf_("[random-plus] random_plus.ini could not be written: player %d's choices last until the game closes", menu.who + 1);
    else if (verbose) logf_("[random-plus] player %d's Random saved (%s)", menu.who + 1, kf);
}
static void describe(Ctx *c) {
    wchar_t t[160];
    char name[NAME] = "";
    uint64_t id = menu.pointed ? u64_at(menu.pointed) : 0;
    bool on = true;
    if (id && GetTickCount64() >= menu.hint_until) {
        if (menu.mii_here) {
            if (!set.miis) strcpy(name, "Miis (random_plus.ini)"), on = false;
            else if (menu.count) strcpy(name, menu.mii[menu.at].name), on = mii_on(name);
        } else if ((id ^ 0x0FD5F7FA78ull) & 0xFFFFFFFFFFull) {
            fighter_name(c, id, name);
            if (name[0]) on = allowed(*menu.fighters, name, false);
        }
    }
    wchar_t w[NAME] = L"";
    MultiByteToWideChar(CP_UTF8, 0, name, -1, w, NAME);
    wchar_t who[40], g[NAME] = L"";
    if (menu.name[0]) { wchar_t nw[NAME]; MultiByteToWideChar(CP_UTF8, 0, menu.name, -1, nw, NAME); swprintf(who, 40, L"%ls", nw); }
    else swprintf(who, 40, L"P%d", menu.who + 1);
    if (menu.group >= 0 && menu.group < groups.n) MultiByteToWideChar(CP_UTF8, 0, groups.g[menu.group].name, -1, g, NAME);
    if (g[0] && (!id || !menu.mii_here) && GetTickCount64() >= menu.hint_until && !menu.pointed_moved)
        swprintf(t, 160, L"%ls  Group: %ls   Y: Only these   L/R: Groups", who, g);
    else if (!w[0]) swprintf(t, 160, L"%ls Random   A: On/Off   Y: All   L/R: Groups   X: Done", who);
    else if (menu.mii_here && menu.count > 1 && set.miis) swprintf(t, 160, L"%ls  %ls: %ls   L/R: %d of %d", who, w, on ? L"On" : L"Off", menu.at + 1, menu.count);
    else swprintf(t, 160, L"%ls  %ls: %ls", who, w, on ? L"On" : L"Off");
    if (!title_stale && !wcscmp(t, title_now)) return;
    wcscpy(title_now, t);
    write_title(c, t);
    title_stale = false;
}
static void switch_one(Ctx *c) {
    uint64_t id = menu.pointed ? u64_at(menu.pointed) : 0;
    if (!id || !((id ^ 0x0FD5F7FA78ull) & 0xFFFFFFFFFFull)) return;
    char name[NAME];
    if (menu.mii_here) {
        if (!set.miis || !menu.count) return;
        strcpy(name, menu.mii[menu.at].name);
        bool on = !mii_on(name);
        AcquireSRWLockExclusive(&lock);
        allow(*menu.miis, name, strcmp(name, RANDOM_MII) != 0, on);
        ReleaseSRWLockExclusive(&lock);
        shade(c, false);   // (Random Mii is on all three tiles)
        return;
    }
    fighter_name(c, id, name);
    if (!name[0]) return;
    bool on = !allowed(*menu.fighters, name, false);
    AcquireSRWLockExclusive(&lock);
    allow(*menu.fighters, name, false, on);
    ReleaseSRWLockExclusive(&lock);
    shade(c, false);   // (fighters with the same name go together)
}
static void switch_all(Ctx *c) {   // all in, or all out when they all were in; the Miis when pointing at one
    List &l = menu.mii_here ? *menu.miis : *menu.fighters;
    bool all = true;
    if (menu.mii_here) {
        if (!set.miis) return;
        all = !l.only && !l.out;
    } else {
        for (uint64_t t = u64_at(menu.tiles), e = u64_at(menu.tiles + 8); t != e && all; t += TILE)
            all = is_mii(c, u64_at(t)) || tile_on(c, t);
    }
    AcquireSRWLockExclusive(&lock);
    memset(&l, 0, sizeof l);
    if (!menu.mii_here && menu.group >= 0 && menu.group < groups.n) {   // only the group L / R points at
        l.only = true;
        l.n = 1;
        snprintf(l.names[0], NAME, "@%s", groups.g[menu.group].name);
    } else l.only = all;
    ReleaseSRWLockExclusive(&lock);
    shade(c, false);
}
static void point(Ctx *c, uint64_t hand) {
    uint64_t body = u64_at(hand + 0x20), place = body ? u64_at(body + 0x100) : 0, was = menu.pointed;
    menu.pointed = 0;
    if (place) {
        float x = *(float *)(place + 0x60), y = *(float *)(place + 0x64);
        for (uint64_t t = u64_at(menu.tiles), e = u64_at(menu.tiles + 8); t != e; t += TILE) {
            const float *b = (const float *)(t + 0x48);
            if (x >= b[0] && x <= b[1] && y >= b[2] && y <= b[3]) { menu.pointed = t; break; }
        }
    }
    if (menu.pointed != was) menu.pointed_moved = true;
    uint64_t id = menu.pointed ? u64_at(menu.pointed) : 0;
    menu.mii_here = id && is_mii(c, id);
    if (menu.mii_here && menu.miis_of != id) list_miis(id);
}
// Each frame of the character select, before the game moves the hands and reads the pads.
static void update_(Ctx *c, void *) {
    uint64_t s = c->x[0], hands = u64_at(s + 0x238), end = u64_at(s + 0x240), tiles = u64_at(s + 0xDD0), held_pad = 0;
    screen = in_smash ? s : 0;
    static int every;
    if (in_smash && ++every % 15 == 0) for (int i = 0; i < 8; i++) name_of(i, css_name[i]);
    if (in_smash && set.menu && tiles && u64_at(tiles) != u64_at(tiles + 8)) {
        bool seen = false;
        for (; hands != end; hands += 0x10) {
            uint64_t h = u64_at(hands + 8), pad = h ? u64_at(h + 0x10) : 0;
            if (pad) pad = u64_at(pad + 8);
            if (!pad || !*(uint8_t *)(h + 0x36)) continue;
            if (h == letting_go) {
                if (u32_at(pad + PAD_A) | u32_at(pad + PAD_B) | u32_at(pad + PAD_X)) { held_pad = pad; continue; }
                letting_go = 0;
            }
            if (!menu.open) {
                int token = (int)u32_at(h + 0x30);
                uint64_t panels = u64_at(s + 0x250);
                if (!(u32_at(pad + PAD_X) & 2) || token < 0 || token > 7 || u64_at(s + 0x258) - panels <= 16ull * token) continue;
                uint64_t panel = u64_at(panels + 16ull * token + 8);
                int who = panel ? (int)u32_at(panel + 0x150) : -1;
                if (who < 0 || who > 7) continue;
                write_names(c);
                memset(&menu, 0, sizeof menu);
                menu.open = seen = true;
                menu.hand = h;
                menu.who = who;
                menu.tiles = tiles;
                menu.group = -1;
                name_of(who, menu.name);
                menu.fighters = &set.fighter[who];
                menu.miis = &set.mii[who];
                if (menu.name[0]) {   // a name tag: its own lists, made now if it has none (everything allowed)
                    AcquireSRWLockExclusive(&lock);
                    Named *x = find_named(set, menu.name, true);
                    if (x) {
                        menu.fighters = &x->f;
                        menu.miis = &x->m;
                        x->has_f = x->has_m = true;
                    }
                    ReleaseSRWLockExclusive(&lock);
                }
                menu.hint_until = GetTickCount64() + 2500;
                title_stale = true;
                held_pad = pad;
                shade(c, false);
                if (verbose) logf_("[random-plus] player %d's Random opened", who + 1);
                continue;
            }
            if (h != menu.hand) continue;
            seen = true;
            held_pad = pad;
            menu.tiles = tiles;
            point(c, h);
            if ((u32_at(pad + PAD_X) | u32_at(pad + PAD_B)) & 2) { close_menu(c, true); letting_go = h; continue; }
            uint32_t a = u32_at(pad + PAD_A) & 2, y = u32_at(pad + PAD_Y) & 2, l = u32_at(pad + PAD_L) & 2, r = u32_at(pad + PAD_R) & 2;
            if (a | y | l | r) menu.hint_until = 0;
            if (a) switch_one(c);
            if (y) switch_all(c);
            if ((l | r) && menu.mii_here && menu.count) menu.at = (menu.at + (r ? 1 : menu.count - 1)) % menu.count;
            else if ((l | r) && groups.n) {   // -1 (All), then each group
                int k = groups.n + 1;
                menu.group = ((menu.group + 1 + (r ? 1 : k - 1)) % k) - 1;
                menu.pointed_moved = false;
            }
            describe(c);
            if (verbose && (a | y | l | r)) {
                char b[300];
                int n = WideCharToMultiByte(CP_UTF8, 0, title_now, -1, b, sizeof b, 0, 0);
                if (n > 0) logf_("[random-plus] menu: %s", b);
            }
        }
        if (menu.open && !seen) close_menu(c, true);   // (that player left)
    }
    if (!held_pad) { orig_update(c); return; }
    uint8_t keep[PAD_TO - PAD_FROM];
    memcpy(keep, (void *)(held_pad + PAD_FROM), sizeof keep);
    memset((void *)(held_pad + PAD_FROM), 0, sizeof keep);
    orig_update(c);
    memcpy((void *)(held_pad + PAD_FROM), keep, sizeof keep);
}

static void chars_(Ctx *c, void *) {   // step "characters" of regular Smash
    uint64_t seq = c->x[0];
    uint32_t d = u32_at(seq + 0x11C);
    if (u32_at(seq + 0x124) == 0) { close_menu(c, false); read_settings(); in_smash = true; }
    orig_chars(c);
    if (d < 0x13 && u32_at(seq + 0xD0 + 4ull * d) != 5) { in_smash = false; screen = 0; close_menu(c, false); }
}

// (Voice Language asks: its button is this menu's while the menu is open)
extern "C" MOD_EXPORT bool random_plus_menu_open() { return menu.open; }

extern "C" MOD_EXPORT void mod_init(const HookApi *a) {
    api = a;
#ifndef SK_SWITCH
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&mod_init, &self);
    const char *f = getenv("RANDOM_PLUS_FORCE_MII");
    force_mii = f && *f && *f != '0';
    force_spot = force_mii && *f == '2';
    f = getenv("RANDOM_PLUS_LOG");
    verbose = force_mii || (f && *f && *f != '0');
#endif
    find_own_dir();
    read_settings();
    struct { uint64_t at; HookFn fn; HookOrig *orig; } h[] = {
        {0x7101A0D540ull, resolve_, &orig_resolve}, {0x71017AAEA0ull, pop_, &orig_pop}, {0x7101A09E20ull, ids_, &orig_ids},
        {0x7101A1CB30ull, panel_, &orig_panel},     {0x71023353A0ull, chars_, &orig_chars},
        {0x7101A2B570ull, update_, &orig_update},   {0x7103776910ull, pane_, &orig_pane}, {SET_TEXT, text_, &orig_text},
        {0x7101796250ull, stage_lists_, &orig_stage_lists},
#ifndef SK_SWITCH   // (a plugin leaves the online arenas alone)
        {0x7101693EF0ull, arena_own_, &orig_arena_own}, {0x71016E5170ull, arena_step_, &orig_arena_step},
        {0x71016FCA10ull, arena_pick_, &orig_arena_pick}, {0x71016EEE20ull, arena_set_, &orig_arena_set},
#endif
        {0x7103667210ull, pad_, &orig_pad}, {0x7103668890ull, pad_gc_, &orig_pad_gc},
        {0x71037A1480ull, box_gone_, &orig_box_gone}, {0x71037A16E0ull, box_free_, &orig_box_free} };
    const int N = sizeof h / sizeof *h;
    int ids[N];
    bool ok = true;
    for (int i = 0; i < N; i++) ok &= (ids[i] = api->install(h[i].at, h[i].fn, 0, h[i].orig)) != 0;
    if (ok) { api->log("[random-plus] ready"); return; }
    for (int id : ids) if (id) api->remove(id);
    api->log("[random-plus] OFF: the game did not take the hooks");
}
