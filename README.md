# Minecraft PE S40

A native, single-player block game for the Nokia 6300 RM-217, 6303 classic RM-443 and Asha 302 RM-813, with a desktop version using the same game code. Generate a survival or creative world, explore, mine, place blocks, and save. On portrait phones, the renderer defaults to 180×240; **Options → 3D** also offers 120×160 and 240×320. The Asha 302 uses its landscape display, defaulting to 240×180 with 160×120 and 320×240 available. Lower resolutions draw faster; the menus and HUD keep the same layout.

## Build and play

Use Python 3 with Pillow. The included `res/` directory provides the textures, sounds and fonts used by both builds. Set `MCPE_RES` to use another resource directory. Run the commands below from the extracted archive root.

For the desktop version, install a C compiler, pkg-config and SDL2, then run:

```sh
bash homebrew/apps/mcpe/host/build.sh
homebrew/build/mcpe-host/mcpe
```

Select **Play**, **Create new**, choose a mode, and select **Start!**. Leave the seed empty for a random world or enter a number. The desktop stores worlds in SDL's per-user application data directory. Pass `--save-dir DIR` to choose a different location.

| Action | Desktop | Nokia keypad | Asha 302 QWERTY |
| --- | --- | --- | --- |
| Navigate menus / select | Arrows / Enter | D-pad / center | D-pad or WASD / center or Enter |
| Forward / back | W / S | 2 / 8 | W / S |
| Strafe left / right | A / D | 4 / 6 | A / D |
| Look | Arrow keys | D-pad | D-pad |
| Jump / swim up | Space | 5 | Space |
| Hold to mine / tap to attack | Left click or Z | Center or 1 | Center or Z |
| Place / use | Right click or X | 3 | Enter or X |
| Previous / next hotbar slot | Q / R | 7 / 9 | Q / R |
| Inventory / crafting | E / C | 0 or left softkey / # | E or left softkey / C |
| Toggle sneak | Left Shift | * | Shift |
| Pause / back | Escape | Right softkey | Right softkey |

On the Asha 302, use your left thumb for WASD and your right thumb for the D-pad, center button and Enter. Russian input uses the same key positions: ЦФЫВ moves, Я mines, Ч places, Й/К changes the hotbar item, У opens inventory, and С opens crafting. Enter lets you place blocks while continuing to move; Z and X are alternate action keys. Space jumps, and auto-jump handles one-block steps. Sneak is a toggle, so walking slowly does not require holding a modifier.

World names accept Latin letters and spaces; seeds accept digits from the Fn layer. Backspace deletes, and Enter or the right softkey finishes text entry. In **Select world**, X (Ч with Russian input) opens the delete confirmation.

In creative mode, tapping mine breaks one block immediately. Holding it repeats at most once every 0.3 seconds. Survival keeps block and tool dependent break times, with the same pause between blocks.

**Options → Sound: off** closes the audio stream. The setting is saved, so the next launch starts without opening audio. Turning sound back on starts a fresh stream.

## Phone build

Follow the [SDK setup](../../../docs/building.md), then run:

```sh
bash homebrew/build.sh mcpe
```

Copy `homebrew/dist/mcpe/MCPES40.jar` to the phone's Gallery or memory card, then open **Minecraft S40** and select **Check firmware**, then **Play**. The JAR contains the launcher, native game and assets, so it can be installed on its own. The same JAR selects the phone profile, display orientation and controls automatically. See [device compatibility](../../docs/devices.md) for firmware requirements. The Asha 302's first firmware check can take a while; RAM Booster is not required.

Worlds default to phone storage in `C:/predefgallery/mcpe6300/worlds/`. Press left or right in **Select world** to browse the SD card in `E:/games/mcpe6300/worlds/`. New worlds use the selected location. In the pause menu, **Save copy to phone** or **Save copy to SD** keeps the original and continues play in the copy.

Opening and saving a world from an older build converts it to the compact format. During a save, the game needs enough free space for a new copy. It removes the previous files after the new save completes.

New worlds have winding caves, sandy shores and snow-covered spruce forests. Auto-jump climbs a one-block ledge when there is room overhead. In creative mode, double-tap jump to toggle flight, hold jump to rise and hold sneak to descend.

This is a reimplementation of Pocket Edition 0.6.1 gameplay. The terrain generator, mobs and crafting implement a subset of the original game. Multiplayer is unavailable. Use worlds created by this version.

## Replay the desktop demo

From the extracted archive root, use a new save directory so the first menu entry creates a world:

```sh
homebrew/build/mcpe-host/mcpe --replay homebrew/apps/mcpe/host/playthrough.txt --save-dir demo-worlds --record demo.bgra --audio demo.pcm
```

The replay feeds the desktop key bindings at 20 frames per second and writes the 240×320 framebuffer and 11025 Hz mono signed 16-bit PCM. It creates world seed 42, walks, turns, uses the selected item, mines, opens inventory, then saves and reopens the world.

## Compare rendering performance

Run `bash homebrew/apps/mcpe/host/bench.sh host` for host timings or `bash homebrew/apps/mcpe/host/bench.sh arm` for ARMv5TE instruction counts. An optional second argument selects a scene width of `120`, `180` or `240`. The ARM benchmark uses the phone build's Clang and game compiler flags, the Arm GNU embedded toolchain with newlib, and QEMU's ARM926 model. Set `ARM_CLANG` to compare a different Clang build.

The benchmark reports the cost of generating survival seed 42, then samples world entry, a turn at spawn, a close view of the ground and a chunk crossing at a 48-block draw distance. Each measured frame includes one simulation tick, software drawing, the HUD and conversion to the 240×320 display buffer. Audio, the physical display driver and frame pacing are outside the measurement.
