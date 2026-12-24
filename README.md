# Dynamic Immersion UI (DIUI)

SKSE plugin that finds every part of the gameplay UI, vanilla or added by mods, and shows each one only when it is needed.

**Status: 0.1.0, not yet built or tested in game.**

## What it does

- Reads the HUD and every gameplay overlay that is loaded, down to the individual parts, and lists them in game.
- Each element has an on/off switch and a mode: Dynamic, Always Showing or Always Off.
- Dynamic elements get their situations picked automatically. A dropdown shows all of them so you can change the picks.
- Hotkeys show a whole set of elements: 1 second fade in, 10 seconds on screen, 2 second fade out.
- Does not touch the main menu, the pause menu, the Tween menu or any other full-screen menu.

Switching an element **off** hands it back to the game or its own mod. **Always Off** hides it.

## Default hotkeys

| Key | Set |
|---|---|
| Numpad 1 | Vitals |
| Numpad 2 | Combat |
| Numpad 3 | Weapons and Magic |
| Numpad 4 | Navigation |
| Numpad 5 | Status and Character |
| Numpad 6 | Messages and Prompts |
| Numpad 7 | Companions |
| Numpad 8 | Other Widgets |
| Numpad 0 | Everything |

## Requirements

- SKSE and Address Library for SKSE Plugins
- SKSE Menu Framework, for the in-game pages

Disable ImmersiveHUD SKSE and iHUD first. They control the same elements, so DIUI pauses itself while either one is running.

## Limits

Widgets that a mod draws with ImGui instead of Flash are not covered yet. Known: Spell Hotbar, Skyrim Party Sheet, Maxsu Detection Meter.

VR is not supported.

## Files

- Settings: `SKSE/Plugins/DIUI.ini` (with MO2, in Overwrite)
- Log: `Documents/My Games/Skyrim Special Edition/SKSE/DIUI.log`. Lists every element found and what was picked for it.

## Build

```
git clone --recursive <this repo>
xmake config -m releasedbg
xmake build DIUI
```

Core tests run on any platform: `g++ -std=c++23 -Isrc tests/test_core.cpp -o test_core && ./test_core`

## License

GPL-3.0. Built on [CommonLibSSE-NG](https://github.com/alandtse/CommonLibSSE-NG). `extern/SKSEMenuFramework.h` is from [SKSE Menu Framework](https://github.com/Thiago099/SKSE-Menu-Framework-3-Example), MIT.
