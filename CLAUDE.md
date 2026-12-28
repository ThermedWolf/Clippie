# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

Clippie is a clipboard manager: a thin bar at the top of the screen, driven by global `Ctrl+Alt` shortcuts. Qt Quick front end, C++20 core. It works on Hyprland; Windows is planned. `README.md` has the features, shortcuts and roadmap.

## Commands

```bash
bin/build                                        # configure and build
bin/test                                         # build, then run every suite offscreen
bin/test -R platform_tests                       # one suite (arguments go to ctest)
cmake --build ~/.cache/clippie-build --target clippie_core_qmllint   # must print no warnings

# One test function, after bin/build:
QT_QPA_PLATFORM=offscreen ~/.cache/clippie-build/platform_tests choosesHowToPaste

~/.cache/clippie-build/clippie                   # run; a second launch toggles the history
~/.cache/clippie-build/clippie --quit
XDG_DATA_HOME=$(mktemp -d) ~/.cache/clippie-build/clippie            # run without the real history
```

Build output goes to `~/.cache/clippie-build` (override with `CLIPPIE_BUILD_DIR`), never into this folder: Syncthing shares it between machines.

## How it fits together

`src/main.cpp` creates every object, connects them, and hands them to `src/qml/Main.qml` as required properties. The parts don't know about each other, so follow a feature from there.

- `src/core/` has no platform code. `BarController` is the state machine (Strip, Buttons, Row, Grid) behind hover and arrow keys. `HistoryModel` shows what `HistoryStore` (SQLite) holds and delays a clear so it can be undone.
- `src/platform/` talks to the desktop. Linux-only code sits behind `CLIPPIE_LINUX_DESKTOP`.
- `src/qml/` is layout and animation. Every color, size, radius and duration comes from `Tokens.qml`.

**Shortcuts** run inside the compositor. `HyprlandShortcuts` sends `hyprland_session.lua` to Hyprland through `hyprctl eval`. The script adds the bindings and reports back with `hl.dsp.event(...)`, which arrives on Hyprland's `.socket2.sock` as `custom>>clippie:<message>`. A config reload wipes the script, so it is sent again on `configreloaded`.

**Pasting:** the script announces `Ctrl+Alt+1`–`9` only after both modifiers are released, since held modifiers would turn typed letters into shortcuts. `TextPaster` then picks a method for the active window: type through `wtype`, or place the text on the clipboard and send Ctrl+V (Ctrl+Shift+V in terminals).

**Drag to copy** never sends Ctrl+C. The app under the pointer publishes its primary selection, and `ClipboardMonitor` copies that if it changed during the drag.

**The bar's window keeps one size** and only the panel inside it animates. `OverlayWindow.inputArea` limits which part takes the pointer.

@AGENTS.md
