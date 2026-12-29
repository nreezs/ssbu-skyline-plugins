# SSBU Skyline plugins

Source code of six Skyline plugins for Super Smash Bros. Ultimate **13.0.5**.

| Plugin | What it does | Source |
|---|---|---|
| Character First | Pick the characters first, then the stage | `src/character_first.cpp` |
| Stock Bar | Change the number of stocks from the character select | `src/stock_bar.cpp` |
| Quick Select | Skip the rules screen, with 3 stocks and 10 minutes set | `src/quick_select.cpp` |
| Random Plus | Choose which fighters, Miis and stages Random can pick | `src/random_plus.cpp` |
| Voice Language | Change a fighter's voice language on the character select | `src/voice_language.cpp` |
| Keep Costume | Keep the costume you played with after a match | `src/keep_costume.cpp` |

- `src/`: what each plugin does in the game. This is the main code.
- `switch/<plugin>/`: the small Rust project that makes it a Skyline plugin.
- `switch/shared/`: the part all six share. It connects the code in `src/` to Skyline.
- `include/hook.h`: from [OpenSmash-Ultimate](https://github.com/OpenSmash-Ultimate/OpenSmash-Ultimate).

There are no game files here.

## Tested

On the Eden emulator 0.2.1 with game version 13.0.5, Skyline and ARCropolis. Not tested on a real Switch yet.

## Building

The build script expects an [OpenSmash-Ultimate](https://github.com/OpenSmash-Ultimate/OpenSmash-Ultimate) folder that is already set up with your own copy of the game, plus Rust nightly with cargo-skyline in `deps/rust`.
Put this repository in it as `custom-mods`, then run this in Git Bash from the OpenSmash folder:

```sh
sh custom-mods/switch/build.sh
```

The plugins end up in `custom-mods/switch/out/<plugin>/plugin.nro`.

## How it was made

The code was written with [Claude Code](https://claude.com/claude-code), an AI tool by Anthropic. The ideas, design decisions and playtesting are by nreezs.

## Licence

GPL-3.0-or-later, see `LICENSE`.
