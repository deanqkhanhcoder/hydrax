# Hydrax

Hydrax runs mouse and keyboard macros for Blox Fruits on Roblox. It works on 64-bit Windows 10 and 11. The C++20 app and its React dashboard ship in a single `hydrax.exe`. You don't need to install a separate runtime.

## Get started

1. Download `hydrax.exe` from [Releases](https://github.com/deanqkhanhcoder/hydrax/releases/latest) and put it in its own folder.
2. Run `hydrax.exe`. If Roblox runs as administrator, run Hydrax as administrator too.
3. Click the Hydrax icon in the system tray to open the dashboard. Right-click it to pause, stop all macros, or quit.
4. Open Roblox and try a hotkey. To test in another app, turn on **Allow macros outside Roblox** in Settings. Turn it off when you're done.

The dashboard runs locally at `http://127.0.0.1:47750`. Open it from the tray so your browser gets the current session token. New installations use English. You can switch to Vietnamese in Settings.

Hydrax saves your settings and combos automatically in `hydrax.ini` next to the executable.

## Default hotkeys

| Hotkey | Action |
| --- | --- |
| `F1` | Start or release mouse lock |
| `MB4` | Start or stop repeating `r` |
| `MB5` | Run the selected combo once |
| `F9` | Start or stop recording a combo |
| `F10` | Stop all macros and release held keys and mouse buttons |

You can change each hotkey in Settings.

By default, macros run only while Roblox (`RobloxPlayerBeta.exe` or `Windows10Universal.exe`) has focus. Hydrax releases held inputs when you switch away from Roblox, press `Alt+Tab` or the Windows key, or use the emergency stop.

## Mouse lock and key repeat

Press `F1`, then hold and release the right mouse button. Hydrax keeps the button down until you press `F1` again. This matches `roblox_macro.ahk`. Turn on **Lock immediately** to skip the mouse click.

Key repeat holds `r` for 5 ms and waits 5 ms between presses by default. You can change both timings, the trigger, and the repeated key. In **Toggle** mode, press the trigger once to start and again to stop. In **Hold** mode, keep the trigger pressed.

## Combo builder

Select a combo to edit it. You can create, rename, duplicate, or delete combos. The default sequence comes from `roblox_macro.ahk` and holds each key for 50 ms. Numbers in parentheses show the delay after each key in milliseconds.

`3 → x (500) → z → 1 (300) → c (500) → x (500) → z`

- Drag a step along the timeline to move it, or select it and use the arrow buttons.
- Choose `Key`, `LMB`, `RMB`, or `Wait`. For a key, type its name or click **Set key** and press it.
- New combos default to a 50 ms hold and a 100 ms delay. **Apply to all** replaces individual timings. **Use defaults** temporarily overrides them. Turn it off to restore the saved values.
- Press `F9` to record keys and mouse clicks across windows. Press `F9` again or `Esc` to finish. Recording replaces the selected combo's steps.

## Build from source

Use 64-bit Windows 10 or 11 with MinGW-w64 (`g++`, `windres`, `mingw32-make`), Node.js 20+, and Python 3.8+. Run these commands from the repository root.

```powershell
npm --prefix ui install
npm --prefix ui run build
mingw32-make embed test release
```

The build writes `hydrax.exe` and `dist/hydrax.exe`.

## Windows security warnings

Windows releases are unsigned. SmartScreen or antivirus software may warn you the first time you run Hydrax. You can compare the file's SHA-256 checksum with the one on the release page or build from source.
