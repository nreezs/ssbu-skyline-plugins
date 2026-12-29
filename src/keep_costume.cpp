// keep_costume: the character select brings back added costumes too (OpenSmash, PC port).
// The players' records (0x7105308798, 0x1C8 each) hold character +0x10 and costume +0x20 from match to match. When the
// character select opens, 0x7101839390 first sets every costume from the ninth on back to the first: the game itself has
// only eight. Right after, still in there, it asks for each player's pictures (0x710183B6C0: x1 character, x2 costume; the
// call that returns to 0x710183A170), the first use of the costumes: they are put back at the first of these calls.
#include "hook.h"
#include <stdio.h>

#ifdef SK_SWITCH   // the Skyline plugin (custom-mods/switch): the game is loaded anywhere, and thread_local isn't there
#define GAME(a) sk_game(a)
#define thread_local
#else
#define GAME(a) (a)
#endif

static const HookApi *api;
static HookOrig o_open, o_next;
static thread_local bool waiting;
static thread_local int player;
static thread_local uint8_t kept[8];
static thread_local uint64_t who[8];

static uint8_t &costume(int i) { return *(uint8_t *)(GAME(0x71053087B8ull) + 0x1C8 * i); }
static uint64_t character(int i) { return *(uint64_t *)(GAME(0x71053087A8ull) + 0x1C8 * i); }
static void back() {
    if (!waiting) return;
    waiting = false;
    for (int i = 0; i < 8; i++)
        if (kept[i] >= 8 && !costume(i) && character(i) == who[i]) {
            costume(i) = kept[i];
            char m[64];
            snprintf(m, sizeof m, "[keep-costume] player %d: costume %d again", i + 1, kept[i] + 1);
            api->log(m);
        }
}
static void open_(Ctx *c, void *) {
    for (int i = 0; i < 8; i++) { kept[i] = costume(i); who[i] = character(i); }
    waiting = true;
    player = 0;
    o_open(c);
    back();
}
static void pictures_(Ctx *c, void *) {
    if (c->x[30] == 0x710183A170ull) {
        back();
        if (player < 8) c->x[2] = costume(player++);
    }
    o_next(c);
}

extern "C" MOD_EXPORT void mod_init(const HookApi *a) {
    api = a;
    bool ok = api->install(0x710183B6C0ull, pictures_, nullptr, &o_next) && api->install(0x7101839390ull, open_, nullptr, &o_open);
    api->log(ok ? "[keep-costume] ready" : "[keep-costume] could not be installed");
}
