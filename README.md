# Dynamic Immersion UI (DIUI)

SKSE plugin that finds every part of the gameplay UI, vanilla or added by mods, and shows each one only when it is needed.

**Status: 0.2.1, not yet built or tested in game.**

## What it does

- Finds gameplay UI however it gets on screen: the game's own HUD, Flash widgets and menus, widgets drawn with ImGui inside a mod's DLL, and HUD widgets drawn through SKSE Menu Framework.
- Picks up elements that only appear in certain moments (loot lists, boss bars, oxygen) when they first appear, and keeps them listed after that.
- Each element has a mode: Dynamic, Always Showing or Always Off.
- Dynamic elements get their situations picked automatically. A dropdown shows all of them so you can change the picks.
- Hotkeys show a whole set of elements: 1 second fade in, 10 seconds on screen, 2 second fade out.
- Does not touch the main menu, the pause menu, the Tween menu or any other full-screen menu.

## Default hotkeys

| Key | Set |
|---|---|
| Ctrl + Numpad 1 | Vitals |
| Ctrl + Numpad 2 | Combat |
| Ctrl + Numpad 3 | Weapons and Magic |
| Ctrl + Numpad 4 | Navigation |
| Ctrl + Numpad 5 | Status and Character |
| Ctrl + Numpad 6 | Messages and Prompts |
| Ctrl + Numpad 7 | Companions |
| Ctrl + Numpad 8 | Other Widgets |
| Ctrl + Numpad 0 | Everything |

Either Ctrl works. Left Ctrl is Skyrim's default sneak key, so Right Ctrl avoids sneaking by accident.

## Requirements

- SKSE and Address Library for SKSE Plugins
- SKSE Menu Framework, for the in-game pages

## Other HUD mods

DIUI overrides them. Nothing has to be disabled.

- Its opacity is applied last, right before each UI movie is drawn.
- Opacity and visibility writes from ImmersiveHUD SKSE are blocked. Add other DLLs to `sOverrideMods` in the INI.
- iHUD is held off through its own `iHUDEnabled` switch. That value is stored in the save, so turn iHUD back on in its MCM if you remove DIUI.

## Limits

- Widgets drawn with ImGui have no names inside, so their parts are listed by place on screen. A mod that draws everything on one full-screen layer is a single element.
- Always Showing can't make an ImGui widget appear while its mod isn't drawing it.
- ImGui menus that neither pause the game nor show the game's cursor can't be told apart from widgets.

VR is not supported.

## Files

- Settings: `SKSE/Plugins/DIUI.ini` (with MO2, in Overwrite)
- Everything found so far: `SKSE/Plugins/DIUI_Found.txt`. Delete it to start the list over.
- Log: `Documents/My Games/Skyrim Special Edition/SKSE/DIUI.log`. Lists every element found and what was picked for it.

## Build

```
git clone --recursive <this repo>
xmake config -m releasedbg
xmake build DIUI
```

Core tests run on any platform: `g++ -std=c++23 -Isrc tests/test_core.cpp -o test_core && ./test_core`

## License

GPL-3.0. Built on [CommonLibSSE-NG](https://github.com/alandtse/CommonLibSSE-NG). Hooks use [MinHook](https://github.com/TsudaKageyu/minhook) (BSD-2-Clause). `extern/SKSEMenuFramework.h` is from [SKSE Menu Framework](https://github.com/Thiago099/SKSE-Menu-Framework-3-Example), MIT.
