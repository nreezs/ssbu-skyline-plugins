# SSBU mods: Skyline and OpenSmash

Eight gameplay mods for Super Smash Bros. Ultimate **13.0.5**.
Six work on emulator / Switch (Skyline) and on the PC port ([OpenSmash](https://github.com/OpenSmash-Ultimate/OpenSmash-Ultimate)). Two are only for the PC port.

## Downloads

Click a mod's name to see how to install and use it.

| Mod | What it does | Skyline (emulator / Switch) | OpenSmash (PC) |
|---|---|---|---|
| [Character First](guides/character-first.md) | Pick your characters first, then the stage. | [Download](https://github.com/nreezs/ssbu-skyline-plugins/releases/latest/download/Character_First_Skyline.zip) | [Download](https://github.com/nreezs/ssbu-skyline-plugins/releases/latest/download/Character_First_OpenSmash.zip) |
| [Random Plus](guides/random-plus.md) | You decide which fighters, Miis and stages Random can pick. | [Download](https://github.com/nreezs/ssbu-skyline-plugins/releases/latest/download/Random_Plus_Skyline.zip) | [Download](https://github.com/nreezs/ssbu-skyline-plugins/releases/latest/download/Random_Plus_OpenSmash.zip) |
| [Quick Select](guides/quick-select.md) | Smash opens right on the character select, no rules screen first. | [Download](https://github.com/nreezs/ssbu-skyline-plugins/releases/latest/download/Quick_Select_Skyline.zip) | [Download](https://github.com/nreezs/ssbu-skyline-plugins/releases/latest/download/Quick_Select_OpenSmash.zip) |
| [Stock Bar](guides/stock-bar.md) | Change the number of stocks from the character select. | [Download](https://github.com/nreezs/ssbu-skyline-plugins/releases/latest/download/Stock_Bar_Skyline.zip) | [Download](https://github.com/nreezs/ssbu-skyline-plugins/releases/latest/download/Stock_Bar_OpenSmash.zip) |
| [Voice Language](guides/voice-language.md) | Choose the voice language of each fighter on the character select. | [Download](https://github.com/nreezs/ssbu-skyline-plugins/releases/latest/download/Voice_Language_Skyline.zip) | [Download](https://github.com/nreezs/ssbu-skyline-plugins/releases/latest/download/Voice_Language_OpenSmash.zip) |
| [Keep Costume](guides/keep-costume.md) | Extra costumes stay selected after a match. | [Download](https://github.com/nreezs/ssbu-skyline-plugins/releases/latest/download/Keep_Costume_Skyline.zip) | [Download](https://github.com/nreezs/ssbu-skyline-plugins/releases/latest/download/Keep_Costume_OpenSmash.zip) |
| [Stock Squad](guides/stock-squad.md) | Play a different fighter on every stock. | Not available | [Download](https://github.com/nreezs/ssbu-skyline-plugins/releases/latest/download/Stock_Squad_OpenSmash.zip) |
| [Arena Fighter Change](guides/arena-fighter-change.md) | Change fighter in a Battle Arena without losing your place. | Not available | [Download](https://github.com/nreezs/ssbu-skyline-plugins/releases/latest/download/Arena_Fighter_Change_OpenSmash.zip) |

Every zip also has a README with the same steps. All files are on the [releases page](https://github.com/nreezs/ssbu-skyline-plugins/releases/latest).

## Which version do I need?

- **Skyline:** you play on an emulator or a modded Switch, and already have Skyline and ARCropolis working.
- **OpenSmash:** you play the PC port on Windows.

You need your own copy of the game, version 13.0.5. There are no game files here.

## Quick install

**Skyline**

1. Close the game and unzip the download.
2. Copy the mod's folder (for example `stock-bar`) to `sd:/ultimate/mods/`. In Eden, find the SD card with File > Open Eden Folder, then `sdmc`.
3. Start the game and switch the mod on in the ARCropolis menu.
4. Close the game completely and start it again.

**OpenSmash**

1. Close the game and unzip the download.
2. Copy the mod's folder (for example `Stock Bar`) to the `mods` folder inside your OpenSmash folder.
3. Open the OpenSmash launcher, go to Mods and switch the mod on.
4. Start the game.

To remove a mod, close the game and delete its folder.

## Good to know

- **Keep Costume** also needs [Character Select Preservation](https://gamebanana.com/mods/458245) by Devory.
- **Quick Select** is meant to be used with **Character First**. Without it, Smash opens on the stage select.
- **Stock Squad** is for offline play only.
- **Arena Fighter Change:** everyone in the arena should have it.

## Tested

- **Skyline versions:** Eden emulator 0.2.1 with Skyline and ARCropolis. **Not tested on a real Switch yet**, or on other emulators.
- **OpenSmash versions:** OpenSmash 0.6.3 on Windows 11. Online arena features were only tested with two games on one PC, not over the internet.
- The mods were tested together as a set, not each one alone. Each mod's page says what was and wasn't tested.

Found a problem? Open an [issue](https://github.com/nreezs/ssbu-skyline-plugins/issues) and say which mod, which version and what else you have installed.

## Source code

- `src/`: what each mod does in the game. This is the main code, shared by both versions.
- `opensmash/`: the info and settings files of the OpenSmash versions.
- `switch/<plugin>/`: the small Rust project that makes a mod a Skyline plugin.
- `switch/shared/`: the part all six plugins share. It connects the code in `src/` to Skyline.
- `include/hook.h`: from OpenSmash-Ultimate.

### Building

You need an OpenSmash-Ultimate folder that is already set up with your own copy of the game. Put this repository in it as `custom-mods`, then run in Git Bash from the OpenSmash folder:

```sh
sh custom-mods/build.sh          # OpenSmash versions: custom-mods/build/dll/<name>.dll
sh custom-mods/switch/build.sh   # Skyline versions: custom-mods/switch/out/<plugin>/plugin.nro
```

The Skyline versions also need Rust nightly with cargo-skyline in `deps/rust`.

## How they were made

The code was written with [Claude Code](https://claude.com/claude-code), an AI tool by Anthropic. The ideas, design decisions and playtesting are by nreezs.

## Licence

GPL-3.0-or-later, see `LICENSE`.
