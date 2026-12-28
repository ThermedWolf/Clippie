# Clippie: notes for agents

Qt Quick front end, C++20 core. `bin/test` builds and runs everything; `cmake --build ~/.cache/clippie-build --target clippie_core_qmllint` must stay free of warnings.

## Layout

- `src/core/`: storage, history model, bar state (`BarController`), theme. No platform code.
- `src/platform/`: clipboard, overlay window, Hyprland shortcut, single instance. Linux-only code sits behind `CLIPPIE_LINUX_DESKTOP`.
- `src/qml/`: layout only. Every color, size and duration comes from `Tokens.qml`.

## Rules

- Idle must cost nothing: react to events, never poll.
- Never log copied text.
- Never edit the user's Hyprland config. Shortcuts are added at run time, re-added after `configreloaded`, and never replace someone else's binding.
- Build output stays outside this folder, which Syncthing shares between machines.

## Decisions

- Pasting (phase 2): typing animation only for short single-line text. Multi-line text, long text and terminals get a real paste, because a typed line break acts as Enter.
- Windows (phase 4): accept only the left Alt key for Ctrl+Alt. AltGr is also delivered as Ctrl+Alt, and AltGr+5 types € on US-International.
- Text only. No images or files.

## Wayland traps

- A layer surface shown before it has a size kills the app. `Main.qml` sets `visible` in `Component.onCompleted`, and the offscreen tests cannot catch a regression, so start the app on Hyprland after touching the window.
- The bar's surface keeps one size and only its panel animates. `inputArea` limits which part takes the pointer.
- The shortcut uses `hl.dsp.event(...)`, which arrives on Hyprland's `.socket2.sock` as `custom>>clippie:history`.
- When testing with injected keys, first check that the bar is open. Otherwise the keys go to the user's active window.
