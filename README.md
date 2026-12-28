# Clippie

A clipboard manager for Linux and Windows: a thin bar at the top of your screen that keeps every text you copy within reach.

**Status: in development.** Everything below works on Hyprland and Windows; sharing between devices is next.

## What works now

- Every text you copy is saved, up to 500 copies. Copying the same text again moves it to the front.
- Hover the bar for its buttons: History, Pause saving, Clear history (with undo) and Settings.
- Browse your copies in one row or a larger grid, and paste one into the app you were using.
- Hold `Ctrl+Alt` and drag over text to copy it; it flies into the bar.
- Short single lines are typed out letter by letter. Multi-line or long text, and anything going into a terminal, is pasted at once.
- Copies that a password manager marks as private are never saved.
- The bar follows the colors of your Omarchy theme or of Windows, or uses colors you pick.
- In the settings you can also turn off each animation, change the shortcuts, choose Dutch or English, and start Clippie when you log in.

These are the default shortcuts. The keys you hold and the history letter can be changed.

| Shortcut | Action |
|---|---|
| Hold `Ctrl+Alt` and drag | Copy the selected text on release |
| `Ctrl+Alt+1` … `9` | Paste the most recent copy, the second most recent, and so on, once you let go of the keys |
| `Ctrl+Alt+V` | Open or close the history |
| `←` / `→` | Select a newer or older copy |
| `↓` | Show more copies, then move down |
| `↑` | Move up, back to one row, then close |
| `Enter` or click | Paste the selected text |
| `Esc` or click elsewhere | Close |

## Install

### Windows

Run `ClippieSetup`, which needs no administrator rights. It is in the artifacts of the latest [Windows build](https://github.com/ThermedWolf/Clippie/actions/workflows/windows.yml). It is not signed, so Windows warns about an unknown publisher: choose **More info**, then **Run anyway**.

- Only the left `Alt` key counts, so `AltGr` keeps typing characters such as €.
- Windows keeps Clippie's shortcuts out of apps that run as administrator.

### Linux

Needs CMake, Ninja, a C++20 compiler, Qt 6.9 or newer, `layer-shell-qt` and `kguiaddons`. The typing animation uses `wtype`; without it, text is pasted at once.

```bash
bin/install    # builds, then installs into ~/.local with an app menu entry
```

Start Clippie from the app menu. From its first start on, it also starts when you log in; you can turn that off in the settings.

`clippie --history` opens or closes the history of the running app, so any desktop can bind a key to it. `clippie --settings` opens the settings and `clippie --quit` stops it.

## Your data

Copies stay on this computer, unencrypted, in `~/.local/share/clippie/history.db`. Only your user account can read the file. Your settings are in `~/.config/clippie/settings.ini`. On Windows both files are in `%LOCALAPPDATA%\clippie`; uninstalling leaves them there. Clearing the history overwrites the deleted text.

## Roadmap

1. **Bar and history** (done on Hyprland)
2. **Copy and paste** (done on Hyprland)
3. **Settings** (done on Hyprland)
4. **Windows** (done)
5. **Device sync**: encrypted, directly between your own devices

## License

[MIT](LICENSE)
