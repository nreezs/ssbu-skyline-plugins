// The stages of the stage select, by the game's own name (ui_stage_db.prc: ui_stage_id = hash40("ui_stage_" + label))
// and the name the English game shows. Shared by Random Plus (the stage filter) and the arena stage pick.
// A stage a mod adds (ui_stage_db.prcx) is not here: it is named by its label when that is known (KNOWN_CUSTOM),
// else "stage <hash>", and belongs to "custom" in a list.
#pragma once
#include <stdint.h>
#include <string.h>

struct StageName { const char *label, *name; };
static const StageName STAGES[] = {
    {"battle_field", "Battlefield"}, {"battle_field_l", "Big Battlefield"}, {"battle_field_s", "Small Battlefield"},
    {"end", "Final Destination"}, {"mario_castle64", "Peach's Castle"}, {"dk_jungle", "Kongo Jungle"},
    {"zelda_hyrule", "Hyrule Castle"}, {"yoshi_story", "Super Happy Tree"}, {"kirby_pupupu64", "Dream Land"},
    {"poke_yamabuki", "Saffron City"}, {"mario_past64", "Mushroom Kingdom"}, {"mario_castledx", "Princess Peach's Castle"},
    {"mario_rainbow", "Rainbow Cruise"}, {"dk_waterfall", "Kongo Falls"}, {"dk_lodge", "Jungle Japes"},
    {"zelda_greatbay", "Great Bay"}, {"zelda_temple", "Temple"}, {"metroid_zebesdx", "Brinstar"},
    {"yoshi_yoster", "Yoshi's Island (Melee)"}, {"yoshi_cartboard", "Yoshi's Story"}, {"kirby_fountain", "Fountain of Dreams"},
    {"kirby_greens", "Green Greens"}, {"fox_corneria", "Corneria"}, {"fox_venom", "Venom"},
    {"poke_stadium", "Pokemon Stadium"}, {"mother_onett", "Onett"}, {"mario_pastusa", "Mushroom Kingdom II"},
    {"metroid_kraid", "Brinstar Depths"}, {"fzero_bigblue", "Big Blue"}, {"mother_fourside", "Fourside"},
    {"mario_dolpic", "Delfino Plaza"}, {"mario_pastx", "Mushroomy Kingdom"}, {"kart_circuitx", "Figure-8 Circuit"},
    {"wario_madein", "WarioWare, Inc."}, {"zelda_oldin", "Bridge of Eldin"}, {"metroid_norfair", "Norfair"},
    {"metroid_orpheon", "Frigate Orpheon"}, {"yoshi_island", "Yoshi's Island"}, {"kirby_halberd", "Halberd"},
    {"fox_lylatcruise", "Lylat Cruise"}, {"poke_stadium2", "Pokemon Stadium 2"}, {"fzero_porttown", "Port Town Aero Dive"},
    {"fe_siege", "Castle Siege"}, {"pikmin_planet", "Distant Planet"}, {"animal_village", "Smashville"},
    {"mother_newpork", "New Pork City"}, {"ice_top", "Summit"}, {"icarus_skyworld", "Skyworld"},
    {"mg_shadowmoses", "Shadow Moses Island"}, {"luigimansion", "Luigi's Mansion"}, {"zelda_pirates", "Pirate Ship"},
    {"poke_tengam", "Spear Pillar"}, {"75m", "75 m"}, {"mariobros", "Mario Bros."},
    {"plankton", "Hanenbow"}, {"sonic_greenhill", "Green Hill Zone"}, {"mario_3dland", "3D Land"},
    {"mario_newbros2", "Golden Plains"}, {"mario_paper", "Paper Mario"}, {"zelda_gerudo", "Gerudo Valley"},
    {"zelda_train", "Spirit Train"}, {"kirby_gameboy", "Dream Land GB"}, {"poke_unova", "Unova Pokemon League"},
    {"poke_tower", "Prism Tower"}, {"fzero_mutecity3ds", "Mute City SNES"}, {"mother_magicant", "Magicant"},
    {"fe_arena", "Arena Ferox"}, {"icarus_uprising", "Reset Bomb Forest"}, {"animal_island", "Tortimer Island"},
    {"balloonfight", "Balloon Fight"}, {"nintendogs", "Living Room"}, {"streetpass", "Find Mii"},
    {"tomodachi", "Tomodachi Life"}, {"pictochat2", "PictoChat 2"}, {"mario_uworld", "Mushroom Kingdom U"},
    {"mario_galaxy", "Mario Galaxy"}, {"kart_circuitfor", "Mario Circuit"}, {"zelda_skyward", "Skyloft"},
    {"kirby_cave", "The Great Cave Offensive"}, {"poke_kalos", "Kalos Pokemon League"}, {"fe_colloseum", "Coliseum"},
    {"flatzonex", "Flat Zone X"}, {"icarus_angeland", "Palutena's Temple"}, {"wario_gamer", "Gamer"},
    {"pikmin_garden", "Garden of Hope"}, {"animal_city", "Town and City"}, {"wiifit", "Wii Fit Studio"},
    {"punchoutsb", "Boxing Ring"}, {"xeno_gaur", "Gaur Plain"}, {"duckhunt", "Duck Hunt"},
    {"wreckingcrew", "Wrecking Crew"}, {"pilotwings", "Pilotwings"}, {"wufuisland", "Wuhu Island"},
    {"sonic_windyhill", "Windy Hill Zone"}, {"rock_wily", "Wily Castle"}, {"pac_land", "Pac-Land"},
    {"mario_maker", "Super Mario Maker"}, {"sf_suzaku", "Suzaku Castle"}, {"ff_midgar", "Midgar"},
    {"bayo_clock", "Umbra Clock Tower"}, {"mario_odyssey", "New Donk City Hall"}, {"zelda_tower", "Great Plateau Tower"},
    {"spla_parking", "Moray Towers"}, {"dracula_castle", "Dracula's Castle"}, {"jack_mementoes", "Mementos"},
    {"brave_altar", "Yggdrasil's Altar"}, {"buddy_spiral", "Spiral Mountain"}, {"dolly_stadium", "King of Fighters Stadium"},
    {"fe_shrine", "Garreg Mach Monastery"}, {"tantan_spring", "Spring Stadium"}, {"pickel_world", "Minecraft World"},
    {"ff_cave", "Northern Cave"}, {"xeno_alst", "Cloud Sea of Alrest"}, {"demon_dojo", "Mishima Dojo"},
    {"trail_castle", "Hollow Bastion"},
};
enum { VANILLA_STAGES = sizeof STAGES / sizeof STAGES[0] };
// Stages that mods add which are known by name (their label is in the mod's stage folder).
static const StageName KNOWN_CUSTOM[] = { {"dossun_palace", "Thwomp's Palace"}, {"photostage", "Photo Stage"} };
static const char *const FORMS[3] = { "Normal", "Battlefield", "Omega" };

static uint32_t crc32_(const char *s, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) { c ^= (uint8_t)s[i]; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1))); }
    return ~c;
}
static uint64_t hash40_(const char *s) { size_t n = strlen(s); return (uint64_t)n << 32 | crc32_(s, n); }
static uint64_t stage_hash(const char *label) { char b[80] = "ui_stage_"; strncat(b, label, 70); return hash40_(b); }
