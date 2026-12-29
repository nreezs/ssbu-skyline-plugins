# Quick Select

Choosing Smash skips the rules screen, with 3 stocks, 10 minutes and no items already set. The cursor also moves a bit faster.

**Download:** [Skyline version](https://github.com/nreezs/ssbu-skyline-plugins/releases/latest/download/Quick_Select_Skyline.zip) (emulator / Switch) or [OpenSmash version](https://github.com/nreezs/ssbu-skyline-plugins/releases/latest/download/Quick_Select_OpenSmash.zip) (PC)

## How to use it

- Choose Smash in the menu.
- To get the rules screen back, point at the yellow bar at the top of the character select and press Y. Press it again to skip. Your choice is saved.
- The bar only shows text about this if you also have Stock Bar. Y works either way.

## What it does

- You can turn the skip on or off from the character select, so you never lose the rules screen.
- The stocks and minutes can be changed in the settings file.
- The cursor runs at 1.3 times the normal speed. You can set it from 0.5 to 2, and 1 is the normal speed.
- Your saved rulesets are not changed.
- It is meant to be used with Character First. Without it, Smash opens on the stage select, because that is what comes after the rules in the normal game.

## Skyline version (emulator / Switch)

**You need**

- Super Smash Bros. Ultimate, version 13.0.5
- Skyline and ARCropolis, already installed and working

**Install**

1. Close the game and unzip the download.
2. Copy the "quick-select" folder to sd:/ultimate/mods/ on your SD card. On an emulator, use the emulator's own SD card folder. In Eden: File > Open Eden Folder, then "sdmc".
3. Check that you end up with sd:/ultimate/mods/quick-select/plugin.nro
4. Start the game and switch the mod on in the ARCropolis menu.
5. Close the game completely and start it again.
6. To check it: choose Smash. The rules screen should be skipped.

**Settings**

The settings file is made the first time the game starts with the mod: sd:/ultimate/quick_select/

**Remove**

Close the game and delete the "quick-select" folder from "mods". You can delete the settings folder too.

**Only in this version**

- Settings: sd:/ultimate/quick_select/quick_select.ini

**Tested:** Eden emulator 0.2.1, game version 13.0.5: skipping the rules, a match with 3 stocks and 10 minutes, and the Y button.

**Not tested:**

- A real Switch.
- Other emulators.
- Using it without Character First.
- The exact cursor speed. It was judged by eye, not measured.
- This mod completely on its own. The mods were tested together as a set.

## OpenSmash version (PC)

**You need**

- OpenSmash for Windows
- Super Smash Bros. Ultimate, version 13.0.5

**Install**

1. Close the game and unzip the download.
2. Copy the "Quick Select" folder to the "mods" folder inside your OpenSmash folder.
3. Check that you end up with mods/Quick Select/info.toml and a "native" folder next to it.
4. Open the OpenSmash launcher, go to Mods and switch on "Quick Select". New mods are off until you do this.
5. Start the game.
6. To check it: choose Smash. The rules screen should be skipped.

**Settings**

The settings file is made the first time the game starts with the mod: config/quick_select/ in your OpenSmash folder

**Remove**

Close the game and delete the "Quick Select" folder from "mods". You can delete the settings folder too.

**Only in this version**

- Settings: config/quick_select/quick_select.ini

**Tested:** OpenSmash 0.6.3 on Windows 11, game version 13.0.5: skipping the rules, bringing them back, and a match with the rules it sets.

**Not tested:**

- Other OpenSmash versions, Linux and macOS.
- Using it without Character First.
- The exact cursor speed. It was judged by eye, not measured.
- This mod completely on its own. The mods were tested together as a set.

[Back to all mods](../README.md)
