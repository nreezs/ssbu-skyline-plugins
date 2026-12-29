// Character First (PC port) - regular Smash: Rules -> Characters -> Stage -> match.
//
// The game runs these screens as numbered steps (its "melee normal" sequence). Each step's handler writes the
// number of the next step when its screen closes. This mod lets every handler run unchanged and only swaps the
// number it wrote. Nothing in the save, the rules or the match record is touched.
#include "hook.h"
#include <stdio.h>

static const HookApi *api;
static HookOrig orig_rules, orig_stage, orig_chars, orig_unlock;

enum { MODES = 1, RULES = 2, STAGE = 4, CHARS = 5, MATCH = 6, UNLOCK = 7 };
static uint32_t &u32_at(uint64_t a) { return *(uint32_t *)a; }
static const uint64_t STACK = 0xD0, DEPTH = 0x11C, STARTED = 0x124, PREV = 0x128;
static const uint32_t MAX_DEPTH = 0x13;

static bool after_match;   // this character select followed a match (the stage screen asks)

static const char *name(uint32_t s) {
    switch (s) {
        case MODES: return "menu";
        case RULES: return "rules";
        case STAGE: return "stage";
        case CHARS: return "characters";
        case MATCH: return "match";
        case UNLOCK: return "after match";
        default: return "other";
    }
}

// Runs the handler of step `self`; when it wrote a next step, `map` says which one to use instead.
static void step(Ctx *c, HookOrig orig, uint32_t self, uint32_t (*map)(uint32_t)) {
    uint64_t seq = c->x[0];
    uint32_t depth = u32_at(seq + DEPTH);
    if (depth >= MAX_DEPTH) { orig(c); return; }
    uint64_t slot = seq + STACK + 4ull * depth;
    orig(c);
    uint32_t wrote = u32_at(slot);
    if (wrote == self) return;
    uint32_t next = map(wrote);
    char line[96];
    snprintf(line, sizeof line, "[character-first] %s -> %s (%u)%s", name(self), name(next), next, next == wrote ? "" : " (reordered)");
    api->log(line);
    u32_at(slot) = next;
}

static void rules_(Ctx *c, void *) {
    step(c, orig_rules, RULES, [](uint32_t n) -> uint32_t { return n == STAGE ? CHARS : n; });
}
static void chars_(Ctx *c, void *) {
    uint64_t seq = c->x[0];
    if (u32_at(seq + STARTED) == 0) {
        uint32_t prev = u32_at(seq + PREV);
        if (prev == MATCH || prev == UNLOCK) after_match = true;
        else if (prev != STAGE) after_match = false;
    }
    // OK goes to the stage screen; Back goes to the rules.
    step(c, orig_chars, CHARS, [](uint32_t n) -> uint32_t { return n == MATCH ? STAGE : n == STAGE ? RULES : n; });
}
static void stage_(Ctx *c, void *) {
    uint64_t seq = c->x[0];
    // "Came from the characters" means "backing out" to this handler, and it skips the screen when the rules pick
    // the stage. Going forward it must look like it did before: from the rules, or from a match.
    if (u32_at(seq + STARTED) == 0 && u32_at(seq + PREV) == CHARS) u32_at(seq + PREV) = after_match ? UNLOCK : RULES;
    step(c, orig_stage, STAGE, [](uint32_t n) -> uint32_t { return n == CHARS ? MATCH : n == RULES || n == MODES ? CHARS : n; });
}
static void unlock_(Ctx *c, void *) {
    step(c, orig_unlock, UNLOCK, [](uint32_t n) -> uint32_t { return n == STAGE ? CHARS : n; });
}

extern "C" MOD_EXPORT void mod_init(const HookApi *a) {
    api = a;
    int ids[4] = { api->install(0x7102334830ull, rules_, 0, &orig_rules), api->install(0x7102335820ull, stage_, 0, &orig_stage),
                   api->install(0x71023353a0ull, chars_, 0, &orig_chars), api->install(0x7102336340ull, unlock_, 0, &orig_unlock) };
    if (ids[0] && ids[1] && ids[2] && ids[3]) { api->log("[character-first] ready"); return; }
    for (int id : ids) if (id) api->remove(id);   // all or nothing: half an order would be a dead end
    api->log("[character-first] OFF: the game did not take the hooks");
}
