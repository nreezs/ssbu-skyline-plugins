// Stock Squad (PC port) - regular Smash with stocks: every stock can be another character.
//
// On the character select, a player whose token is placed presses X: that pick joins their line-up and the token comes
// back for the next one. Y takes the last one out. The placed token is always the line-up's last character.
// In the match, each lost stock brings the next character of the line-up in through the game's own respawn; a line-up
// shorter than the stocks starts again from its first character. Nobody has to make one: without it, nothing changes.
// How the game's parts work: DESIGN-NOTES.md, "Stock Squad".
#include "hook.h"
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const HookApi *api;
static HookOrig o_chars, o_css, o_fill, o_entry, o_appear, o_hud, o_slot, o_text, o_pane, o_name, o_files;
static bool verbose;

static uint32_t &u32(uint64_t a) { return *(uint32_t *)a; }
static uint64_t &u64(uint64_t a) { return *(uint64_t *)a; }
static uint8_t &u8(uint64_t a) { return *(uint8_t *)a; }
static void logf_(const char *f, ...) {
    char b[500];
    va_list v;
    va_start(v, f);
    vsnprintf(b, sizeof b, f, v);
    va_end(v);
    api->log(b);
}
// Calls a game function from a hook; every register the caller may use is put back.
static uint64_t call(Ctx *c, uint64_t fn, uint64_t a = 0, uint64_t b = 0, uint64_t d = 0, uint64_t e = 0) {
    uint64_t x[32], v[16];
    memcpy(x, c->x, sizeof x);
    memcpy(v, c->v, sizeof v);
    c->x[0] = a; c->x[1] = b; c->x[2] = d; c->x[3] = e;
    api->call(c, fn);
    uint64_t r = c->x[0];
    memcpy(c->x, x, sizeof x);
    memcpy(c->v, v, sizeof v);
    return r;
}

enum { PLAYERS = 8, MOST = 5, RECORD = 0x260 };
static const uint64_t ROSTER = 0x710532F730ull, RULES = 0x710530A974ull, RECORDS = 0x71052C5180ull + 0x5B0, MODE = 0x71053050F0ull, RANDOM = 0x0FD5F7FA78ull;
static bool none(uint64_t chara) { return (chara >> 56) == 0xC1 && !(chara & 0xFFFFFFFFFFull); }

// ---- the line-ups, made on the character select ----------------------------------------------------------------
// A pick is the part of the game's player set-up that belongs to the character: who and which costume (+0x18, 9 bytes),
// and a Mii's name, outfit, hat, moves and face (+0x38 to +0xC8).
struct Pick { uint8_t who[9], look[0x90]; bool random; };
static Pick bank[PLAYERS][MOST];   // the picks before the placed one
static int banked[PLAYERS];
static bool in_css, redraw;
static uint32_t mode;              // the game's word for the mode being played, as regular Smash has it

static int most() {   // how many characters a line-up may have under the chosen rules (0: no stocks, no line-ups)
    if (u8(RULES + 1) != 1) return 0;
    int s = u8(RULES + 6);
    return s < MOST ? s : MOST;
}
static void take(Pick &p, uint64_t setup) { memcpy(p.who, (void *)(setup + 0x18), 9); memcpy(p.look, (void *)(setup + 0x38), 0x90); }
static void put(const Pick &p, uint64_t setup) { memcpy((void *)(setup + 0x18), p.who, 9); memcpy((void *)(setup + 0x38), p.look, 0x90); }

enum { PAD_A = 0x1A8, PAD_B = 0x1AC, PAD_Y = 0x1B4, PAD_X = 0x1E4 };
static struct { uint64_t hand; int token; float x, y; } last_token[PLAYERS];   // the token each hand placed last

static uint64_t panel_at(uint64_t s, int i) {
    uint64_t b = u64(s + 0x250);
    return i < 0 || i >= PLAYERS || u64(s + 0x258) - b <= 16ull * i ? 0 : u64(b + 16ull * i + 8);
}
static bool is_random(uint64_t chara) { return !((chara ^ RANDOM) & 0xFFFFFFFFFFull); }

// A Random in the line-up: the game's own draw, on a copy of the set-up. (Random Plus knows whose it is by the place it
// is called from and the register that holds the player there.)
static uint8_t random_setup[0x400];   // a set-up with Random chosen, as the panel had it
static void draw(Ctx *c, int who, Pick &p) {
    alignas(16) static uint8_t setup[0x400], out[0x400];
    struct { uint64_t begin, end, cap; } all = {};
    memcpy(setup, random_setup, sizeof setup);
    memset(out, 0, sizeof out);
    call(c, 0x71017AACC0ull, (uint64_t)&all);   // every fighter Random has
    uint64_t x30 = c->x[30], x24 = c->x[24];
    c->x[30] = 0x7101833FA8ull;
    c->x[24] = who;
    call(c, 0x7101A0D540ull, (uint64_t)setup, (uint64_t)out, (uint64_t)&all, 0);
    c->x[30] = x30;
    c->x[24] = x24;
    if (all.begin) call(c, 0x710392EB40ull, all.begin);
    take(p, (uint64_t)setup);
    p.random = true;
    if (verbose) logf_("[stock-squad] player %d: Random gives %llx c%02d", who + 1, (unsigned long long)u64((uint64_t)setup + 0x18), p.who[8]);
}

// ---- what the screen says: the title bar for a moment, and "2/3" before the name on the player's panel ----------
static const uint64_t SET_TEXT = 0x71037A2270ull;
static uint64_t title, name_view;                // the title bar's text box; the panel view being named
static wchar_t title_was[128];
static bool our_text, title_ours;
static ULONGLONG title_until;
static struct { uint64_t view, box; wchar_t name[64]; bool stale; } label[PLAYERS];   // by panel

static void write(Ctx *c, uint64_t box, const wchar_t *t) {
    our_text = true;
    call(c, SET_TEXT, box, (uint64_t)t, wcslen(t));
    our_text = false;
}
static void fighter_name(Ctx *c, uint64_t chara, wchar_t out[40]) {
    out[0] = 0;
    uint64_t texts = u64(0x710593BC60ull);
    if (texts) texts = u64(texts);
    if (!texts) return;
    uint64_t key[16] = {};
    call(c, 0x710230B520ull, (uint64_t)key, chara, 1);
    const uint16_t *t = (const uint16_t *)call(c, 0x71037A4450ull, texts, (uint64_t)key + 8);
    int n = 0;
    for (int i = 0; t && t[i] && i < 120 && n < 39; i++) {
        if (t[i] == 0xE) { i += 3 + t[i + 3] / 2; continue; }   // a formatting tag
        out[n++] = t[i] < 32 ? L' ' : t[i];
    }
    out[n] = 0;
}
static void say(Ctx *c, const wchar_t *f, ...) {
    wchar_t w[160];
    va_list v;
    va_start(v, f);
    vswprintf(w, 160, f, v);
    va_end(v);
    if (verbose) { char b[300]; if (WideCharToMultiByte(CP_UTF8, 0, w, -1, b, sizeof b, 0, 0) > 0) logf_("[stock-squad] says: %s", b); }
    if (!title) return;
    write(c, title, w);
    title_ours = true;
    title_until = GetTickCount64() + 3500;
}
static void labelled(int i, int who, wchar_t out[80]) {
    if (who >= 0 && who < PLAYERS && banked[who] && label[i].name[0] && most() > 1) swprintf(out, 80, L"%d/%d %ls", banked[who] + 1, most(), label[i].name);
    else wcscpy(out, label[i].name);
}
static uint64_t screen;
static void name_(Ctx *c, void *) {              // a panel shows a character (its view, the character, ...)
    uint64_t was = name_view;
    name_view = c->x[0];
    o_name(c);
    name_view = was;
}
static void pane_(Ctx *c, void *) {              // the title bar is made
    uint64_t out = c->x[8], from = c->x[30];
    o_pane(c);
    if (from != 0x7101A24528ull) return;
    uint64_t p = u64(out + 8);
    title = p ? u64(p + 0x10) : 0;
    title_was[0] = 0;
    title_ours = false;
    memset(label, 0, sizeof label);
}
static void text_(Ctx *c, void *) {
    uint64_t box = c->x[0], from = c->x[30];
    size_t n = (uint32_t)c->x[2];
    if (our_text || !in_css || !c->x[1] || from != 0x710377A264ull) { o_text(c); return; }
    if (title && box == title) {
        if (n > 127) n = 127;
        memcpy(title_was, (void *)c->x[1], 2 * n);
        title_was[n] = 0;
        title_ours = false;
    } else if (name_view && n < 64) {
        for (int i = 0; i < PLAYERS; i++) {
            uint64_t panel = screen ? panel_at(screen, i) : 0;
            if (!panel || u64(panel + 0x5E8) != name_view) continue;
            label[i].view = name_view;
            label[i].box = box;
            memcpy(label[i].name, (void *)c->x[1], 2 * n);
            label[i].name[n] = 0;
            label[i].stale = true;
        }
    }
    o_text(c);
}

// ---- X and Y ------------------------------------------------------------------------------------------------------
static void refresh(int who) { for (int i = 0; i < PLAYERS; i++) if (screen) { uint64_t p = panel_at(screen, i); if (p && (int)u32(p + 0x150) == who) label[i].stale = true; } }
static void add(Ctx *c, uint64_t panel, uint64_t pad, int who, int back) {
    uint64_t setup = panel + 0x1F0, chara = u64(setup + 0x18);
    if (none(chara)) return;
    int m = most();
    if (m < 2) { say(c, L"P%d squad: needs a rule with 2 or more stocks", who + 1); return; }
    if (banked[who] + 1 >= m) { say(c, L"P%d squad is full: %d of %d", who + 1, m, m); return; }
    Pick &p = bank[who][banked[who]++];
    take(p, setup);
    p.random = is_random(chara);
    wchar_t name[40];
    fighter_name(c, chara, name);
    if (p.random) {
        memcpy(random_setup, (void *)setup, 0x1D0);
        draw(c, who, p);
        wcscpy(name, L"Random");
    }
    logf_("[stock-squad] player %d: pick %d is %llx c%02d", who + 1, banked[who], (unsigned long long)chara, p.who[8]);
    say(c, L"P%d squad %d/%d: %ls   Pick the next", who + 1, banked[who], m, name);
    refresh(who);
    if (back) u32(pad + back) = 26;
}
static void css_(Ctx *c, void *) {   // each frame of the character select
    uint64_t s = c->x[0], b = u64(s + 0x238), e = u64(s + 0x240);
    if (!in_css) { o_css(c); return; }
    screen = s;
    if (redraw) {   // back here: each Random in a line-up is drawn again
        redraw = false;
        for (int w = 0; w < PLAYERS; w++) for (int i = 0; i < banked[w]; i++) if (bank[w][i].random) draw(c, w, bank[w][i]);
    }
    for (int i = 0; b != e && i < PLAYERS; b += 0x10, i++) {
        uint64_t h = u64(b + 8), pad = h ? u64(h + 0x10) : 0;
        if (pad) pad = u64(pad + 8);
        if (!pad || !u8(h + 0x36)) continue;
        int token = (int)u32(h + 0x30);
        if (last_token[i].hand != h) { last_token[i].hand = h; last_token[i].token = i; }
        uint64_t body = u64(h + 0x20), place = body ? u64(body + 0x100) : 0;
        if (token >= 0) {
            last_token[i].token = token;
            if (place) { last_token[i].x = *(float *)(place + 0x60); last_token[i].y = *(float *)(place + 0x64); }
        }
        bool x = u32(pad + PAD_X) & 2, y = u32(pad + PAD_Y) & 2;
        if (verbose && (x || y)) logf_("[stock-squad] hand %d: %s, token %d, last %d", i, x ? "X" : "Y", token, last_token[i].token);
        if (token >= 0 || (!x && !y)) continue;   // (a token in hand: the game's, and Random Plus's, own buttons)
        int at = last_token[i].token;
        uint64_t panel = panel_at(s, at);
        int who = panel ? (int)u32(panel + 0x150) : -1;
        if (who < 0 || who >= PLAYERS) continue;
        if (y && banked[who]) {
            wchar_t name[40] = L"Random";
            Pick &p = bank[who][--banked[who]];
            if (!p.random) fighter_name(c, u64((uint64_t)p.who), name);
            say(c, L"P%d squad: %ls is out, %d left", who + 1, name, banked[who] + 1);
            refresh(who);
        }
        if (x) {
            bool held = false;
            for (uint64_t k = u64(s + 0x238); k != e; k += 0x10) held |= u64(k + 8) && (int)u32(u64(k + 8) + 0x30) == at;
            // The token comes back: the player's own by the game's B, another's (a CPU's) by taking it where it was put.
            float dx = place ? *(float *)(place + 0x60) - last_token[i].x : 99, dy = place ? *(float *)(place + 0x64) - last_token[i].y : 99;
            if (!held) add(c, panel, pad, who, at == i ? PAD_B : dx * dx + dy * dy < 900 ? PAD_A : 0);
        }
    }
    o_css(c);
    for (int i = 0; i < PLAYERS; i++) {
        uint64_t panel = panel_at(s, i);
        if (!label[i].stale || !panel || u64(panel + 0x5E8) != label[i].view) continue;
        label[i].stale = false;
        wchar_t w[80];
        labelled(i, (int)u32(panel + 0x150), w);
        write(c, label[i].box, w);
    }
    if (title_ours && GetTickCount64() > title_until) { title_ours = false; write(c, title, title_was); }
}
static void give_back(int id);
static void chars_(Ctx *c, void *) {   // step "characters" of regular Smash
    for (int id = 0; id < PLAYERS; id++) give_back(id);
    uint64_t seq = c->x[0];
    uint32_t d = u32(seq + 0x11C);
    if (u32(seq + 0x124) == 0) {
        uint32_t from = u32(seq + 0x128);
        if (from == 1 || from == 2) memset(banked, 0, sizeof banked);   // from the menu or the rules: a fresh start
        memset(last_token, 0, sizeof last_token);
        in_css = redraw = true;
        screen = 0;
        mode = u32(MODE);
        if (verbose) logf_("[stock-squad] select screen after step %u, rule %d, %d stocks, mode %x", from, u8(RULES + 1), u8(RULES + 6), mode);
    }
    o_chars(c);
    if (d < 0x13 && u32(seq + 0xD0 + 4ull * d) != 5) in_css = false;
}

// ---- the match's records: one per pick, made by the game itself -------------------------------------------------
struct Squad {
    bool asked;
    alignas(16) uint8_t state[0x480]; // the player's set-up for this match
    Pick pick[MOST];
    int n, at;                        // characters, and the one playing
    uint8_t rec[MOST][RECORD];        // each one's record
    int stock, wait;                  // stocks last seen (-1: not yet), frames until the change
    bool dressed, loading, land, show, bit;    // the next one loads / is on its way / the panel still shows the old one / +0x591F bit 0 to give back
};
static Squad squad[PLAYERS];
static uint64_t live(int id) { return RECORDS + (uint64_t)id * RECORD; }

static void record(Ctx *c, int id, int i, uint64_t to) {   // the game builds the record of a player's character i
    Squad &s = squad[id];
    put(s.pick[i], (uint64_t)s.state + 0x70);
    memset((void *)to, 0, RECORD);
    call(c, 0x71017880C0ull, (uint64_t)s.state, id, u8(live(id) + 0xA7), to);
}
// The select screen's answers, kept in two places until the next match: the "VS" picture shows the character found there,
// so the one who starts is put in while the match lasts, and the placed one comes back for the select screen.
struct Answer { uint64_t chara, again; uint8_t colour; };
static struct { bool on; Answer was[2], ours; } answers[PLAYERS];
static Answer *answer(int id, int k) { return (Answer *)(k ? 0x7105309648ull + id * 0x240 : 0x71053087A8ull + id * 0x1C8); }
static void give_back(int id) {
    auto &a = answers[id];
    if (a.on) for (int k = 0; k < 2; k++) if (!memcmp(answer(id, k), &a.ours, 17)) memcpy(answer(id, k), &a.was[k], 17);
    a.on = false;
}
static void show_first(int id, const Pick &p) {
    auto &a = answers[id];
    memcpy(&a.ours.chara, p.who, 8); a.ours.again = a.ours.chara; a.ours.colour = p.who[8];
    for (int k = 0; k < 2; k++) { memcpy(&a.was[k], answer(id, k), 17); memcpy(answer(id, k), &a.ours, 17); }
    a.on = true;
}
// A player's choices are put together for a match (player, set-up to fill). The record is made from them right after.
static void fill_(Ctx *c, void *) {
    uint32_t id = (uint32_t)c->x[0];
    uint64_t state = c->x[1], setup = state + 0x70;
    if (id < PLAYERS) give_back(id);
    o_fill(c);
    if (id >= PLAYERS) return;
    Squad &s = squad[id];
    memset(&s, 0, sizeof s);
    s.stock = -1;
    if (!banked[id] || u32(MODE) != mode || u8(state + 5) != 1 || u32(state + 0x78) > 1 || none(u64(setup + 0x18))) return;
    int n = banked[id] + 1, stocks = u8(state + 0xA);
    if (n > stocks) n = stocks;
    for (int i = 0; i < n; i++) if (i < banked[id]) s.pick[i] = bank[id][i]; else take(s.pick[i], setup);
    memcpy(s.state, (void *)state, sizeof s.state);
    for (int i = n - 1; i >= 0; i--) {
        record(c, id, i, (uint64_t)s.rec[i]);
        logf_("[stock-squad] player %d, character %d of %d: %llx kind %d c%02d", id + 1, i + 1, n,
            (unsigned long long)u64((uint64_t)s.rec[i]), s.rec[i][8], s.rec[i][0x19]);
    }
    put(s.pick[0], setup);   // the game goes on with the first one
    show_first(id, s.pick[0]);
    s.n = n;
}

// ---- the match: the change on a lost stock -----------------------------------------------------------------------
static uint64_t kind_chara(Ctx *c, int kind) { return call(c, 0x7103263E20ull, u64(u64(ROSTER) + 8) + 0x160, kind); }

static void change(Ctx *c, uint64_t e, int id, int next) {
    Squad &s = squad[id];
    uint64_t r = live(id);
    alignas(16) static uint8_t spare[RECORD];
    record(c, id, next, (uint64_t)spare);   // (so that CSK knows who plays now: it keeps that apart)
    for (int i = 0; i < RECORD; i++) if (s.rec[next][i] != s.rec[s.at][i]) u8(r + i) = s.rec[next][i];   // only what belongs to the character
    int kind = s.rec[next][8];
    alignas(16) static uint8_t infos[PLAYERS][0x80];
    uint8_t *info = infos[id];
    memcpy(info, (void *)e, 0x70);
    memset(info + 0x18, 0xFF, 12);
    *(uint32_t *)(info + 0x14) = (uint32_t)call(c, 0x710065DBC0ull, kind, (uint64_t)(info + 0x18));
    *(uint32_t *)(info + 0x28) = kind == 0x6E ? 2 : 1;   // how many play at once: the Ice Climbers
    info[0x41] = s.rec[next][0x19];                      // the costume, before its files are asked for
    memcpy(info + 0x46, s.rec[next] + 0x1A8, 10);        // a Mii's outfit, hat and the like
    info[0x53] = s.rec[next][0x66];
    call(c, 0x7100653240ull, e, (uint64_t)info, 0x710453C1BCull);
    uint64_t now = u64(e + 0xF8);
    memcpy((void *)(now + 0x72), s.rec[next] + 0x1A8, 10);
    for (int i = 0; i < 4; i++) u32(now + 0x390 + 4 * i) = s.rec[next][0x1B2 + i];   // and its four specials
    s.at = next;
    s.loading = true;
}
// A character made by a mod wears its base fighter's costumes from some number on. CSK puts that in a player's record
// when the game asks for the fighter's files (0x710066DCF0). For a player whose files were asked for already the game does
// nothing more there, so the other characters' records can be shown to CSK that way right after.
static void costumes(Ctx *c, int id) {
    Squad &s = squad[id];
    uint64_t all = u64(0x7105324680ull), files = all ? u64(all + 0xE8 + 8 * id) : 0;
    bool can = files && u8(files + 0x4C) & 1;
    for (int i = s.n - 1; i >= 0; i--) {   // the one that starts last, so CSK is left with that one
        int was = s.rec[i][0x19];
        alignas(16) static uint8_t r[PLAYERS][RECORD];
        if (i == s.at) { record(c, id, i, (uint64_t)r[id]); s.rec[i][0x19] = u8(live(id) + 0x19); }
        else if (can) {
            alignas(16) uint8_t none_[16] = {};
            record(c, id, i, (uint64_t)r[id]);   // (CSK remembers whose record a player's last one was)
            r[id][0xA7] = (uint8_t)id;
            call(c, 0x710066DCF0ull, (uint64_t)r[id], (uint64_t)none_);
            s.rec[i][0x19] = r[id][0x19];
        }
        logf_("[stock-squad] player %d, character %d of %d: costume %d -> %d%s", id + 1, i + 1, s.n, was, s.rec[i][0x19], can ? "" : " (files not asked for)");
    }
}
static void files_(Ctx *c, void *) {   // (record, .): the game asks for a player's fighter
    uint64_t r = c->x[0];
    o_files(c);
    for (int id = 0; id < PLAYERS; id++)
        if (r == live(id) && squad[id].n > 1 && !squad[id].dressed) { squad[id].dressed = true; costumes(c, id); }
}
static int status_of(Ctx *c, uint64_t e) {
    static uint64_t fn;
    if (!fn) fn = api->address("_ZN3app8lua_bind30StatusModule__status_kind_implEPNS_26BattleObjectModuleAccessorE");
    uint64_t f = u64(e + 0x4160 + 8 * u8(e + 0x5918));
    return fn && f ? (int)call(c, fn, u64(f + 0x20)) : -1;
}
static void entry_(Ctx *c, void *) {   // each player's slot in the match, each frame
    uint64_t e = c->x[0];
    uint32_t id = u32(e + 0xE0);
    if (id >= PLAYERS || squad[id].n < 2) { o_entry(c); return; }
    Squad &s = squad[id];
    int stock = (int)u32(u64(e + 0xF8) + 0xD8), state = u8(e + 0x5920);
    if (state == 0) s.stock = -1;   // a slot just made (the match, or a sudden death)
    else if (s.stock < 0) {
        if (u64(live(id)) != u64((uint64_t)s.rec[s.at])) { s.n = 0; o_entry(c); return; }   // (a match made some other way)
        s.stock = stock;
    }
    if (s.stock > stock) {
        int st = status_of(c, e);
        if (verbose) logf_("[stock-squad] player %d: %d stocks left, status %x", id + 1, stock, st);
        if (stock > 0 && (st == 0xB5 || st == 0x1D6) && !s.loading) { s.wait = 15; s.asked = false; }   // (dead, or waiting to come back: a stock a teammate took is no KO)
        s.stock = stock;
    } else if (s.stock >= 0) s.stock = stock;
    if (s.wait && u8(e + 0x591B) == 3) s.asked = true;   // the game's one call to come back, before the swap could start
    if (s.wait && !--s.wait) {
        int next = (s.at + 1) % s.n;
        if (!memcmp(s.rec[next], s.rec[s.at], RECORD)) s.at = next;   // the same again: the usual respawn
        else if (state == 6) change(c, e, id, next);
        else s.wait = 1;
    }
    if (s.loading && u8(e + 0x5934) && u8(e + 0x5920) == 3 && u8(e + 0x591C) < 14) call(c, 0x7100650010ull, e);
    if (verbose) {   // the slot's state machine, around a change
        static uint32_t was[PLAYERS]; static int n, f[PLAYERS]; f[id]++;
        uint32_t now = u8(e + 0x5920) | u8(e + 0x591C) << 8 | u8(e + 0x591F) << 16 | (u8(e + 0x5934) | u8(e + 0x591B) << 1 | s.land << 6) << 24;
        if (now != was[id] && n++ < 1500) logf_("[stock-squad]   p%d f%d state %d step %d flags %x pending %d how %d cur %d wait %d load %d land %d", id + 1, f[id], u8(e + 0x5920), u8(e + 0x591C), u8(e + 0x591F), u8(e + 0x5934), u8(e + 0x591B), u8(e + 0x5918), s.wait, s.loading, s.land);
        was[id] = now;
    }
    o_entry(c);
    if (s.loading && u8(e + 0x5934) && u8(e + 0x5920) == 1 && u8(e + 0x591C) == 14) {   // loaded: the respawn takes over
        u8(e + 0x5920) = 4;
        if (s.asked) { u8(e + 0x591B) = 3; s.asked = false; }
        if (u8(e + 0x591F) & 1) { u8(e + 0x591F) &= ~1; s.bit = true; }
        s.loading = false;
        s.land = true;
    }
}
static void appear_(Ctx *c, void *) {
    uint64_t e = c->x[0];
    uint32_t id = u32(e + 0xE0);
    // After a Pokemon Trainer the game's call to come back wants to show the fighter at once, loaded or not. It is
    // remembered (+0x591B is 3 by now), and the fighter appears when it is there.
    if (id < PLAYERS && squad[id].loading) return;
    // With its bit back on, the game makes the Trainer (the person standing by, +0x5A90) in here.
    if (id < PLAYERS && squad[id].land && squad[id].bit) { u8(e + 0x591F) |= 1; squad[id].bit = false; }
    o_appear(c);
    if (id >= PLAYERS || !squad[id].land || u8(e + 0x5920) != 6) return;
    Squad &s = squad[id];
    s.land = false;
    s.show = true;
    logf_("[stock-squad] player %d: character %d of %d comes in", id + 1, s.at + 1, s.n);
}

// ---- the bottom panel --------------------------------------------------------------------------------------------
static uint64_t slots[PLAYERS];
static void slot_(Ctx *c, void *) {   // a slot's picture, name and stocks are set
    uint64_t x = c->x[0];
    int at = (int)u32(x + 0xD8);
    if (at >= 0 && at < PLAYERS) {
        slots[at] = x;
        for (int id = 0; id < PLAYERS; id++) {
            Squad &s = squad[id];
            if (s.n < 2 || s.loading || s.land || (int)u32(live(id) + 0xC) != at) continue;
            int kind = s.rec[s.at][8];
            uint64_t chara = u64((uint64_t)s.rec[s.at]);
            // A character made by a mod: the game would put the fighter it is made from.
            if ((kind >= 36 && kind <= 38) || kind == 90 || kind == 91 || !((kind_chara(c, kind) ^ chara) & 0xFFFFFFFFFFull)) continue;
            u64(x + 0x160) = chara;
            u32(x + 0x168) = s.rec[s.at][0x19];
        }
    }
    o_slot(c);
}
static void hud_(Ctx *c, void *) {
    uint64_t base = u64(c->x[0] + 0x28);
    for (int id = 0; id < PLAYERS; id++) {
        Squad &s = squad[id];
        if (!s.show) continue;
        s.show = false;
        int at = (int)u32(live(id) + 0xC);
        if (at < 0 || at >= PLAYERS) continue;
        if (slots[at]) {
            u64(slots[at] + 0x160) = u64(live(id));
            u32(slots[at] + 0x168) = u8(live(id) + 0x19);
            call(c, 0x710141A9B0ull, slots[at]);
        }
        // The damage number waits for the game's "back in the match" (5).
        uint64_t q = u64(base + at * 0x6E0ull + 0x28), cap = q ? u64(q + 0x138) : 0, n = q ? u64(q + 0x140) : 0;
        if (cap && n < cap) {
            uint64_t last = u64(q + 0x150);   // where the last one was written (an empty queue: where the next one goes)
            if (verbose && last != (u64(q + 0x148) + (n ? n - 1 : 0)) % cap) logf_("[stock-squad] panel %d: queue first %d count %d last %d", at, (int)u64(q + 0x148), (int)n, (int)last);
            if (n) last = (last + 1) % cap;
            uint64_t ev = u64(q + 0x158) + 12 * last;
            u32(ev) = 5; u32(ev + 4) = 0; u32(ev + 8) = 0;
            u64(q + 0x150) = last;
            u64(q + 0x140) = n + 1;
        }
    }
    o_hud(c);
}

extern "C" MOD_EXPORT void mod_init(const HookApi *a) {
    api = a;
    const char *f = getenv("STOCK_SQUAD_LOG");
    verbose = f && *f && *f != '0';
    struct { uint64_t at; HookFn fn; HookOrig *orig; } h[] = {
        {0x71023353A0ull, chars_, &o_chars}, {0x7101A2B570ull, css_, &o_css}, {0x7101787690ull, fill_, &o_fill},
        {0x71006574F0ull, entry_, &o_entry}, {0x7100655F60ull, appear_, &o_appear}, {0x7101420730ull, hud_, &o_hud},
        {0x710141A9B0ull, slot_, &o_slot},   {SET_TEXT, text_, &o_text},
        {0x7103776910ull, pane_, &o_pane}, {0x71019FD290ull, name_, &o_name}, {0x710066DCF0ull, files_, &o_files} };
    const int N = sizeof h / sizeof *h;
    int ids[N];
    bool ok = true;
    for (int i = 0; i < N; i++) ok &= (ids[i] = api->install(h[i].at, h[i].fn, 0, h[i].orig)) != 0;
    if (ok) { api->log("[stock-squad] ready"); return; }
    for (int id : ids) if (id) api->remove(id);
    api->log("[stock-squad] OFF: the game did not take the hooks");
}
