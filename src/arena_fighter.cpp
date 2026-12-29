// Arena Fighter Change: "Change Fighter" and "Change Preferred Stage" in an online Battle Arena without leaving the ring.
//
// The game takes the player out of the ring first (message 0xAF to the host), so with a queue they lose their turn. Here that
// message is left out when it comes from those two buttons, and the player's seat in the coming match is filled again afterwards. The
// match can't start meanwhile, because the "Smash!" prompt waits for every player in the ring.
//
// The session's root r: +0x269C0 its kind (7, 8 arenas), +0x9FF8 this PC's player, S = r + 0xA010 the players; the records of
// player i: S + 0x340 * i + 0x13C88 (the choice) and + 0x13E28 (the ring's copy), 0x1A0 bytes each.
// Addresses: game version 13.0.5.
#include "hook.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static const HookApi *api;
static HookOrig o_leave, o_send, o_slot, o_place, o_fights, o_refresh, o_moved, o_expired, o_button, o_ring, o_panel, o_status;
static bool pressed;   // the leave requests that come next are one of the two buttons'
static bool stage;     // ... and that button was Change Preferred Stage
static bool opened;    // the character or stage select is open by that button, and nothing is chosen yet
static uint32_t u32_at(uint64_t a) { return *(uint32_t *)a; }
static uint64_t u64_at(uint64_t a) { return *(uint64_t *)a; }
static bool in_arena(uint64_t root) { return u32_at(root + 0x269C0) - 7u <= 1; }
static uint64_t call(Ctx *c, uint64_t f, uint64_t x0, uint64_t x1 = 0, uint64_t x2 = 0) {
    Ctx keep = *c;   // (called on the thread's own context, which holds more than Ctx shows)
    c->x[0] = x0; c->x[1] = x1; c->x[2] = x2;
    api->call(c, f);
    uint64_t r = c->x[0];
    *c = keep;
    return r;
}
static int my_place(Ctx *c, uint64_t root) {   // in the ring or its queue: 0-7; else -1
    uint64_t s = root + 0xA010, me = u64_at(root + 0x9FF8);
    if (!me) return -1;
    uint64_t i = call(c, 0x71016F6340ull, s, me) & 0xFF;
    if (i >= 16) return -1;
    uint64_t p = call(c, 0x71016EA290ull, s, i) & 0xFF;
    return p < 8 ? (int)p : -1;
}
static uint64_t the_root() {
    uint64_t g = u64_at(0x71052C4C58ull);
    if (g) g = u64_at(g + 8);
    return g ? u64_at(g + 0x88) : 0;
}
static bool choosing(uint64_t root) {   // on the way to, on or back from the character select, by the button; not ready or in a match (7, 8)
    if (!pressed || !root || !in_arena(root)) return false;
    uint64_t me = u64_at(root + 0x9FF8);
    for (int i = 0; me && i < 16; i++) {
        uint64_t q = root + 0xA018 + 0x78 * i;
        if (u64_at(q) == me) return (u32_at(q + 0x68) & 0xFF) < 7;
    }
    return false;
}
// The same request also comes when the player drops their token elsewhere, and when the "Smash!" prompt runs out: those still leave.
static void button_(Ctx *c, void *) { uint32_t b = (uint32_t)c->x[1]; stage = b == 5; pressed = b == 6 || stage; o_button(c); }   // 6 Change Fighter, 5 Change Preferred Stage
static void moved_(Ctx *c, void *) { if (c->x[30] != 0x7101C5DAC4ull) pressed = false; o_moved(c); }   // the token goes somewhere (that call: a button's)
static void expired_(Ctx *c, void *) { pressed = false; o_expired(c); }
static void leave_(Ctx *c, void *) {   // x0 = the root; asks the host to take this player out of the ring
    uint64_t root = c->x[0];
    int p = pressed && c->x[30] == 0x710188A578ull && in_arena(root) ? my_place(c, root) : -1;
    if (p < 0) { o_leave(c); return; }
    char m[80];
    snprintf(m, sizeof m, "[arena-fighter] choosing a %s, still in place %d", stage ? "stage" : "fighter", p);
    api->log(m);
    c->x[0] = 1;   // (asked; the lobby asks more than once)
}
// The match loads the fighters in its seats. A player's own game fills their seat when their token lands in the ring, marks it as
// changed, and the lobby passes it on to the others. The character select empties the seat, and a player who kept their place never
// lands again, so it is filled here: with the new fighter, or with the same one if they backed out.
static void fill_seat(Ctx *c, uint64_t root, uint64_t who, const char *what) {
    int place = my_place(c, root);
    if (place < 0 || who >= 16) return;
    uint64_t s = root + 0xA010;
    alignas(16) static uint8_t pick[0x1A0];
    uint64_t mine = (uint64_t)pick;
    call(c, 0x71015547E0ull, mine, s + 0x340 * who + 0x13C88);
    if (u32_at(mine + 8) != 2) *(uint32_t *)(mine + 8) = 0;
    *(uint32_t *)(mine + 4) = 6;
    call(c, 0x71016B6A10ull, 0x7105308798ull + 0x1C8 * place, mine);
    if (!*(uint8_t *)(root + 0x26A62)) *(uint64_t *)(root + 0x26A90) |= 0x10ull << place;
    // The character select used the first seat for its own panel: have the lobby fill the other players' seats again.
    for (int k = 0; k < 8; k++) {
        uint64_t seat = s + 0x17088 + 0x1E0 * k;
        if (k != place && *(uint8_t *)seat != 0xFF && *(uint8_t *)(seat + 2)) *(uint64_t *)(s + 0x183B0) |= 0x10ull << k;
    }
    char m[96];
    snprintf(m, sizeof m, "[arena-fighter] %s is in seat %d", what, place);
    api->log(m);
}
static void send_(Ctx *c, void *) {   // x0 = S, x1 = the player, x2 = which record, x3 = to whom
    uint64_t root = c->x[0] - 0xA010, who = c->x[1] & 0xFF;
    bool chosen = c->x[30] == 0x7102376550ull && !(uint32_t)c->x[2] && in_arena(root);   // a choice made on the character select
    o_send(c);
    if (chosen) { opened = false; fill_seat(c, root, who, "the new fighter"); }
}
static void status_(Ctx *c, void *) {   // x0 = the root, x1 = what this player is doing: 3 character select, 4 stage select, 6 in the lobby
    uint64_t root = c->x[0], now = (uint32_t)c->x[1];
    o_status(c);
    if (now == 3 || now == 4) { opened = pressed && in_arena(root); return; }
    bool back = opened && now == 6;
    opened = false;
    if (back && in_arena(root))
        fill_seat(c, root, call(c, 0x71016F6340ull, root + 0xA010, u64_at(root + 0x9FF8)) & 0xFF, stage ? "the same fighter, back from the stages," : "the same fighter");
}
// When the ring changes, the game refreshes an open character select with the coming match's rules and its number of players. The
// arena's has one panel, this player's own, so with two players it reads past its list ("out_of_range: vector") and the game stops.
// Nobody was ever in the ring there. Whoever has a place now keeps the screen as it was opened.
static void refresh_(Ctx *c, void *) {   // x0 = the screen, x1 = the rules
    uint64_t root = the_root();
    if (c->x[30] == 0x7101838D08ull && root && in_arena(root) && my_place(c, root) >= 0) return;
    o_refresh(c);
}
// The same for one panel: it takes the player with that number in the coming match, so panel 1 became the first one in the ring, who
// is somebody else for a guest: they could then neither choose nor go back.
static void panel_(Ctx *c, void *) {   // x0 = the scene's listener, x1 = the panel's number
    uint64_t root = the_root(), scene = u64_at(c->x[0] + 8);
    if (choosing(root) && scene && u64_at(scene + 0xE8) && my_place(c, root) >= 0) return;
    o_panel(c);
}
// The character select also looks up this player's place in the ring and uses it as the number of one of its own panels, but never
// had one there. It gets the answers it always got: no ring, no place. Its scene's code (0x71018300..) asks too, and gets them while
// this player is choosing.
static bool from_select(Ctx *c, uint64_t root) {
    uint64_t at = c->x[30];
    return in_arena(root) && (at - 0x7101A00000ull < 0x40000 || (at - 0x7101830000ull < 0x20000 && choosing(root)));
}
static void slot_(Ctx *c, void *) { if (from_select(c, c->x[0] - 0xA010)) c->x[0] = 0xFF; else o_slot(c); }
static void place_(Ctx *c, void *) { if (from_select(c, c->x[0] - 0xA010)) c->x[0] = 0xFF; else o_place(c); }
static void ring_(Ctx *c, void *) { if (from_select(c, c->x[0])) c->x[0] = 0xFF; else o_ring(c); }
static void fights_(Ctx *c, void *) { if (from_select(c, c->x[0])) c->x[0] = 0; else o_fights(c); }
extern "C" MOD_EXPORT void mod_init(const HookApi *a) {
    api = a;
    struct { uint64_t at; HookFn fn; HookOrig *orig; } hooks[] = {
        {0x71016EA960ull, slot_, &o_slot}, {0x71016EA290ull, place_, &o_place}, {0x710168EB40ull, fights_, &o_fights},
        {0x7101686610ull, ring_, &o_ring},
        {0x71016E4880ull, send_, &o_send}, {0x710168DB60ull, status_, &o_status}, {0x7101A26B10ull, refresh_, &o_refresh}, {0x7101837CF0ull, panel_, &o_panel},
        {0x7101C5D920ull, button_, &o_button}, {0x710189C160ull, moved_, &o_moved},
        {0x710189BAD0ull, expired_, &o_expired}, {0x71016B61A0ull, leave_, &o_leave} };   // (leave_ last: it needs the others)
    int ids[12], n = 0;
    for (auto &h : hooks) {
        ids[n] = a->install(h.at, h.fn, 0, h.orig);
        if (!ids[n]) {
            while (n) a->remove(ids[--n]);
            a->log("[arena-fighter] OFF: the game did not take the hooks");
            return;
        }
        n++;
    }
    a->log("[arena-fighter] ready");
}
