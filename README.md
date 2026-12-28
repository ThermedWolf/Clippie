# Clippie

A clipboard manager for Linux and Windows: a thin bar at the top of your screen that keeps every text you copy within reach.

**Status: in development.** The bar, history, copying and pasting work on Hyprland. There is no installer yet.

## What works now

- Every text you copy is saved, up to 500 copies. Copying the same text again moves it to the front.
- Hover the bar for its buttons: History, Pause saving and Clear history (with undo).
- Browse your copies in one row or a larger grid, and paste one into the app you were using.
- Hold `Ctrl+Alt` and drag over text to copy it; it flies into the bar.
- Short single lines are typed out letter by letter. Multi-line or long text, and anything going into a terminal, is pasted at once.
- Copies that a password manager marks as private are never saved.
- The bar follows the colors of your Omarchy theme.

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

## Build and run

Needs CMake, Ninja, a C++20 compiler, Qt 6.8 or newer and, on Linux, `layer-shell-qt` and `kguiaddons`. The typing animation uses `wtype`; without it, text is pasted at once.

```bash
bin/test                          # build and run the tests
~/.cache/clippie-build/clippie    # start
```

`clippie --history` opens or closes the history of the running app, so any desktop can bind a key to it. `clippie --quit` stops it.

## Your data

Copies stay on this computer, unencrypted, in `~/.local/share/clippie/history.db`. Only your user account can read the file. Clearing the history overwrites the deleted text.

## Roadmap

1. **Bar and history** (done on Hyprland)
2. **Copy and paste** (done on Hyprland)
3. **Settings**: colors, animation levels, shortcuts, Dutch and English, start on boot
4. **Windows**
5. **Device sync**: encrypted, directly between your own devices

## License

[MIT](LICENSE)
