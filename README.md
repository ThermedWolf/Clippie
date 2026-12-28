# Clippie

A clipboard manager for Linux and Windows: a thin bar at the top of your screen that keeps every text you copy within reach.

**Status: in development.** Phase 1 (bar and history) works on Hyprland. There is no installer yet.

## What works now

- Every text you copy is saved, up to 500 copies. Copying the same text again moves it to the front.
- Hover the bar for its buttons: History, Pause saving and Clear history (with undo).
- Browse your copies in one row or a larger grid, and put one back on the clipboard.
- Copies that a password manager marks as private are never saved.
- The bar follows your Omarchy theme.

| Shortcut | Action |
|---|---|
| `Ctrl+Alt+V` | Open or close the history |
| `←` / `→` | Select a newer or older copy |
| `↓` | Show more copies, then move down |
| `↑` | Move up, back to one row, then close |
| `Enter` or click | Copy the selected text |
| `Esc` or click elsewhere | Close |

## Build and run

Needs CMake, Ninja, a C++20 compiler, Qt 6.8 or newer and, on Linux, `layer-shell-qt` and `kguiaddons`.

```bash
bin/test                          # build and run the tests
~/.cache/clippie-build/clippie    # start
```

`clippie --history` opens or closes the history of the running app, so any desktop can bind a key to it. `clippie --quit` stops it.

## Your data

Copies stay on this computer, unencrypted, in `~/.local/share/clippie/history.db`. Only your user account can read the file. Clearing the history overwrites the deleted text.

## Roadmap

1. **Bar and history** (done on Hyprland)
2. **Copy and paste**: `Ctrl+Alt+1`–`9`, hold `Ctrl+Alt` and drag to copy, typing and copy animations
3. **Settings**: colors, animation levels, shortcuts, Dutch and English, start on boot
4. **Windows**
5. **Device sync**: encrypted, directly between your own devices

## License

[MIT](LICENSE)
