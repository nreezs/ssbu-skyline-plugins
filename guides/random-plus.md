# Random Plus

Random normally picks from the whole roster. With this mod each player chooses which fighters their own Random can land on, and you can limit the stages too.

**Download:** [Skyline version](https://github.com/nreezs/ssbu-skyline-plugins/releases/latest/download/Random_Plus_Skyline.zip) (emulator / Switch) or [OpenSmash version](https://github.com/nreezs/ssbu-skyline-plugins/releases/latest/download/Random_Plus_OpenSmash.zip) (PC)

## How to use it

- On the character select of regular Smash, with a token in your hand, press X to open the menu.
- A: turn the fighter you point at on or off.
- Y: turn all of them on or off, or only the group shown.
- L / R: go through the groups. On the Mii square: go through your saved Miis.
- X or B: close the menu. Your list is saved.

## What it does

- Turn fighters on or off one by one, or a whole group at once (Smash 64, Melee and so on). You can add your own groups in a text file.
- Miis can come up too. "Mii" counts as one fighter, so having a lot of Miis doesn't make them more likely. You can get one of your saved Miis or a "Random Mii" made on the spot, with a random type, outfit, hat and moves.
- Lists are saved per name tag, or per player number if you don't use one.
- CPUs can have a list as well: hold the CPU's token and open the menu.
- The stage select's Random can be limited to the stages you want, Battlefield and Omega forms included.

## Skyline version (emulator / Switch)

**You need**

- Super Smash Bros. Ultimate, version 13.0.5
- Skyline and ARCropolis, already installed and working

**Install**

1. Close the game and unzip the download.
2. Copy the "random-plus" folder to sd:/ultimate/mods/ on your SD card. On an emulator, use the emulator's own SD card folder. In Eden: File > Open Eden Folder, then "sdmc".
3. Check that you end up with sd:/ultimate/mods/random-plus/plugin.nro
4. Start the game and switch the mod on in the ARCropolis menu.
5. Close the game completely and start it again.
6. To check it: go to the character select of regular Smash and press X with a token in your hand. The menu should open.

**Settings**

The settings file is made the first time the game starts with the mod: sd:/ultimate/random_plus/

**Remove**

Close the game and delete the "random-plus" folder from "mods". You can delete the settings folder too.

**Only in this version**

- Stages are set in random_plus.ini, on the "stages" line. The file is in sd:/ultimate/random_plus/ and explains every setting.
- The arena features are only in the OpenSmash version. This version leaves online arenas alone.

**Tested:** Eden emulator 0.2.1, game version 13.0.5: the menu, the groups, a list with only two fighters allowed, and a list with one stage.

**Not tested:**

- A real Switch.
- Other emulators.
- More than one human player.
- This mod completely on its own. The mods were tested together as a set.

## OpenSmash version (PC)

**You need**

- OpenSmash for Windows
- Super Smash Bros. Ultimate, version 13.0.5

**Install**

1. Close the game and unzip the download.
2. Copy the "Random Plus" folder to the "mods" folder inside your OpenSmash folder.
3. Check that you end up with mods/Random Plus/info.toml and a "native" folder next to it.
4. Open the OpenSmash launcher, go to Mods and switch on "Random Plus". New mods are off until you do this.
5. Start the game.
6. To check it: go to the character select of regular Smash and press X with a token in your hand. The menu should open.

**Settings**

The settings file is made the first time the game starts with the mod: config/random_plus/ in your OpenSmash folder

**Remove**

Close the game and delete the "Random Plus" folder from "mods". You can delete the settings folder too.

**Only in this version**

- Stages are set in random_plus.ini, on the "stages" line. The file is in config/random_plus/ and explains every setting.
- Arena host: open the Rules window with Y, then use L / R to change whose stage counts.
- In Battle Arenas, a player whose stage choice is Random gets a new stage from their own list every match. The host can choose whose stage counts: take turns, loser picks, random player, or the normal way.

**Tested:** OpenSmash 0.6.3 on Windows 11, game version 13.0.5: fighter lists, groups, name tags, Miis in full matches and stage lists. The arena part was tested with two games on one PC, on a private lobby server.

**Not tested:**

- Other OpenSmash versions, Linux and macOS.
- Arenas over the internet, or with three or more players.
- This mod completely on its own. The mods were tested together as a set.

[Back to all mods](../README.md)
