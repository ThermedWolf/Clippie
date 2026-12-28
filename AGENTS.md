# Clippie: rules for agents

Commands and architecture are in `CLAUDE.md`.

## Rules

- Idle must cost nothing: react to events, never poll.
- Never log copied text, and never pass it as a program argument, which other users can read.
- Never edit the user's Hyprland config, and never replace a shortcut something else already uses.

## Decisions

- Typing animation only for short single-line text outside terminals. A typed line break acts as Enter, which sends chat messages and runs commands.
- Pasting with `Ctrl+Alt+1`–`9` does not reorder the history. Choosing a copy in the history moves it to the front.
- Rounded shapes are Clippie's own look, so `Tokens.qml` ignores the desktop's corner setting and follows only its colors.
- The settings window ignores the chosen bar color, so an unreadable choice can always be undone there.
- Start on boot is turned on once, at the first start of an installed copy. A build folder cannot turn it on, because it may be gone at the next login.
- Dates and times follow the system region, not the chosen language.
- Text only. No images or files.
- Windows: accept only the left Alt key for Ctrl+Alt. AltGr is also delivered as Ctrl+Alt, and AltGr+5 types € on US-International.

## Traps

- Shortcut digits are bound by key position (`code:10`…): with Shift held, the 1 key no longer produces "1". Alt likewise turns into `Meta_L` under Shift.
- Inside a component with a `tokens` property, `tokens: tokens` binds to itself. The shared object has the id `designTokens`.
- `hyprland_session.lua` must not start with a comment: hyprctl reads `--` as a flag.
- Remove bindings through their handles, as `clippie.stop()` does. `hl.unbind(key)` also removes the user's own binding on that key.
- A layer surface shown before it has a size ends the app. `Main.qml` sets `visible` in `Component.onCompleted`. The offscreen tests cannot catch this, so also start the app on Hyprland after changing a window.
- When testing live with injected keys, first check that your own test window is active. Otherwise the keys reach whatever the user is doing.
