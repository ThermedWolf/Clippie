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
- The pop-up for held keys never takes the pointer or the keyboard, and closes when the pointer moves, so dragging to copy keeps working. As a card, a paste that starts from the bar shows its number and never the text.
- Copies and pastes fly as letters by default, or as one card; each has its own switch and style. Letters of a paste go to the middle of the window, also on Windows, so no app is asked for its text cursor. A private copy never flies as letters, since those can be read.
- A paste and its animation start together, as soon as the digit goes down. They never wait for the keys to go up. The pop-up stays until the last letter has left its card, or the letters would come out of nowhere.
- Where the letters of a copy start is a guess from the dragged area (`LetterPlaces`), the same on every system. Asking the app would be exact, but only possible on Windows, and has the cost described below.
- The animation of a paste may ask an app only where the text cursor or field is, never what it contains. Hyprland aims at the middle of the window: finding the field there means turning on the accessibility of every app, which can slow them down. On Windows, asking may turn it on in Chromium apps only, and `WindowsField` first tries the text cursor of Windows itself, which asks the app nothing.
- Digits 1 to 9 and the function keys cannot open the bar or the history: the digits paste, and Ctrl+Alt with a function key switches away from a Linux desktop.
- Text, images and files on a computer. The Android app and the sync are still text only. An image never goes to a device that does not know them.
- Files: the history keeps only where a file is, never what is in it, since copying a file to move it is no request to duplicate it. So a file of any size can be pasted, as it is at that moment. The limit of 100 MB per copy is for sending them to other devices, which comes later, with a switch of its own that is off by default.
- Files: they come before the text and the picture an app adds to them, and that text is not shared either. Cut files are ignored, since they are about to move, and Clippie always pastes a copy.
- Files: only local paths without control characters (`ClipFiles`); anything else is treated as the text it also is. Clippie never opens a file, and on Windows it asks nothing about one on a network: that sends the user's login to a server which any app can name.
- Files: a place is no more secret than a text, so without a keyring it is saved readable as well. What is saved is checked again when it is read.
- Files in a terminal: pasted as one line of quoted paths, so that no name can act as a command.
- Limits: an image is at most 25 MB as a PNG and 50 megapixels, and the saved history 1 GB. Beyond that the oldest images go first, and never the newest copy.
- Everything on the clipboard comes from an app that may be hostile. Say how much you want before you read, never on the main thread on Linux, and read nothing that is not needed: `CopyReader` decides that for every system.
- Images: only PNG, checked by `ClipImage` before anything else decodes them. Every app offers PNG, and each other format is one more decoder to attack. Never let Qt guess the format. `ClipImage` also takes out the notes in a PNG, which are compressed: a file of 680 KB took 1.2 GB of memory. So a pasted image has no notes any more.
- Images marked as private are ignored: not kept, not shown, not shared.
- Images are only saved encrypted. Without a keyring text is still saved readable, but a screenshot can show anything, so then images are not saved and the bar says so.
- The saved history is encrypted. Without a keyring, or a working Keystore on Android, it stays readable rather than being lost, and an encrypted history whose key cannot be read is left untouched: never make a new key for it, or write readable text into it.
- `share/clippie.svg` is the logo. `share/windows/clippie.ico` is made from it (16 to 256 px), so change both together.
- A new version number goes into both `CMakeLists.txt` (which the Ubuntu package uses too) and `share/arch/PKGBUILD`; `bin/package` stops when they differ.
- Sync is automatic between devices the user added; there is no share button. A device is added only after someone accepts it on that device and then confirms the code on the asking one. Without that second step a stranger can pose as the device and accept itself.
- A received copy is never passed on to a third device, and clearing the history stays on that device.
- The firewall is only opened after the user agrees, in the bar at the first start or later in the settings. `Firewall` reads the rules of `ufw`, so it does not ask when the port is open already. The rules let in only the private address ranges, not the network of that moment, since a laptop moves between networks.
- Private copies (marked by a password manager) are shared only when the user turns that on, and each device can be left out. They never wait for a device that is away, and leave the receiving clipboard after 30 seconds. A connection can look alive while the other device sleeps, so Clippie sends an `offer` first and the text (`private`) only after a quick `want`. The receiver refuses a text that comes long after its `want`, in case it slept in between.
- Private copies made on a computer stay in its history until Clippie ends, unless the user turns that off. They exist only in memory (`PrivateCopies`): never write them to a file, also not encrypted. The history and the pop-up never get their text, only the length, which the user can hide. Received ones are not kept, and Android keeps none.
- A private copy is pasted, never typed, and leaves the clipboard after 30 seconds. Choosing one in the history does not send it to other devices.
- Copies a device missed go into its history only, never on its clipboard.
- A device that is not discoverable gives its name and kind only to the user's own devices and to one the user is adding, also in `hello`.
- Copying every drag is off by default, since it replaces the clipboard with each selection. It rests while Clippie is paused.
- Ubuntu: 26.04 and newer only. 24.04 has a Qt that is too old, and would need a package with a Qt of its own.
- Ubuntu: full features through an extension for GNOME Shell, at the cost of logging out once and of checking it with every new GNOME (`shell-version` in `metadata.json`). Without one there is no holding, no dragging and no typing.
- Ubuntu: the extension answers only the Clippie installed beside it, which it checks by the file of the calling process. Anyone else on the session bus could use it to type or to follow keys. Never loosen that. It does not stop a hostile program of the same user, which can load itself into Clippie, so the extension also catches only the few keys Clippie needs. Clippie reaches it through the name of GNOME Shell, since its own name can be taken by others while the screen is locked.
- Ubuntu: Clippie turns its extension on once. After that, one that is off was turned off by the user, so Clippie only tells that.
- Ubuntu: `Ctrl+Alt+Space` opens the bar, since GNOME uses Ctrl+Alt with the arrow keys.
- Ubuntu: a paste through the clipboard waits until the held keys are up, unlike elsewhere. GNOME adds them to every key, also to those of an extension, and offers no way around it. Typed text does not wait: it goes through the input method.
- Windows: accept only the left Alt key for Ctrl+Alt. AltGr is also delivered as Ctrl+Alt, and AltGr+5 types € on US-International. That is why shortcuts use a hook and not `RegisterHotKey`, which only probes for taken keys.
- Windows: never send plain Ctrl+C to a terminal. Without a selection it stops the running program. Windows Terminal passes on Ctrl+Shift+C as well then, so it gets Ctrl+Insert. A copy nobody asked for (`copyEveryDrag`) uses Ctrl+Insert in ordinary apps too, since they can contain a terminal.
- Android: an accessibility service (`CopyWatcher`) notices copies, off until the user turns it on. The first start asks once, since many would otherwise miss it. It may only look for signs of a copy, and never keeps or sends anything else it can see. It misses some copies, so the selection menu, Share, the button and the Clippie keyboard stay.
- Android: any app can open `SaveTextActivity` and so save a text without a tap. That is accepted: Android does not tell such an app from the share menu, every app can write to the clipboard anyway, and asking each time would spoil sharing.
- Android: the app follows the phone's language, so it has no setting for that. It follows the phone's colors too, until the user picks a background or highlights, with the same ready-made colors as the desktop.
- The bar in the picture of a device has the color of its lit bar (the highlights), not of the resting one, which can be nearly the same as the screen it is drawn on. It is grey while one of the user's devices is away.
- A phone's picture always has the bar at the top, in the color of its edge handle: showing the side of the handle looked bad. Other devices show their bar where it is.
- Android: the signing key and its password live in `~/.local/share/clippie-android-key`, never in the project, which Syncthing and GitHub share. GitHub has them only as secrets, for release builds of a tag. Never read or replace them: installed apps can only be updated with that key.
- Updates: nothing is downloaded before the user agrees. On a computer Clippie then installs it; on Android it only downloads, and the user installs it. Copies somebody built are never checked, since no release can replace them.
- Updates: a file without a matching SHA-256 from GitHub is never installed. On Linux the administrator's part checks it again on a copy of its own, since any program of the user can change the download while the password is asked.
- Android: `targetSdk` stays at 36 for now. From 37 on, Android asks a permission for the local network.

## Traps

- `KSystemClipboard` and `QClipboard::mimeData` read on the main thread and without any limit, and `imageData()` decodes whatever format the other app names. On Linux Clippie therefore only writes with them, and reads with `WaylandClipboard` or `X11Clipboard`. `tests/fake_wayland.h` and `fake_x11.h` send copies without an end.
- Windows: `QMimeData::imageData` decodes a PNG of another app in whatever format its data looks like. `WindowsClipboard` therefore takes the raw bytes, and `ClipImage` checks them, the pixels of Windows (`checkDib`) too. When an app gave only `CF_DIB`, do not read the `CF_DIBV5` that Windows makes of it: every pixel can be transparent there.
- Asking about a file can hang for minutes when its disk or network folder does not answer. Use `LocalFiles`, which gives up after half a second and never keeps Clippie from quitting.
- Windows: a list of files (`CF_HDROP`) comes from an app that may have filled it in wrong. `WindowsClipboard` reads it itself, with a limit, instead of through Qt or the shell.
- SQLite frees pages one step at a time with `incremental_vacuum`, and `QSqlQuery` takes only one step. The history uses `auto_vacuum = FULL`, which needs nothing.
- The content of a window that shows for the first time has no size yet. An animation that starts right then must take the size of the window itself, or it starts at the wrong place.
- No answer from the running Clippie does not mean that none runs: on Windows a command only arrives once its main thread reads it. Only the lock file (`SingleInstance::becomeFirst`) decides whether a launch may start.
- A crash report contains the private copies, so on Linux `main.cpp` sets `RLIMIT_CORE` to 1. To debug a crash, take that out of your own build. `PR_SET_DUMPABLE` is no replacement: the desktop portal then refuses Clippie.
- Hyprland keeps the release of a mouse button from the app after a binding took the press. Whoever takes it must also send the release, or the drag never ends.
- Windows: `setMask` also cuts off what is drawn, so `OverlayWindow` shrinks it only after the panel has closed.
- Windows: a hook that answers slowly delays every key in every app, and Windows then drops it. Do nothing in it but decide and post to the main thread.
- Windows: `SendInput` inside a hook can call that same hook again, for example when the user moves the mouse at that moment. Never send while holding a lock, and finish changing the state first.
- Windows: everything Clippie sends carries `WindowsInput::Marker`, or its own hook would react to it.
- Windows: Alt or Win released on its own opens a menu. When a key in between is held back from the app, send `tapUnusedKey()`.
- Shortcut digits are bound by key position (`code:10`…): with Shift held, the 1 key no longer produces "1". Alt likewise turns into `Meta_L` under Shift.
- Inside a component with a `tokens` property, `tokens: tokens` binds to itself. The shared object has the id `designTokens`.
- Hyprland sends `input.keyboard.key` before it runs the binding of that key, and finds key names such as `Control_L` through the keymap of the config.
- Hyprland adds the modifiers the user holds to every keyboard, also to a virtual one such as that of `wtype`, and matches bindings by keycode with them. Letters typed that way while Ctrl+Alt is held act as shortcuts, and no setting prevents it. Keys sent with `send_key_state` go straight to the app.
- `hyprctl eval` puts the script in its arguments, which other users can read. Send anything about a copied text over `.socket.sock`, as `HyprlandPaster` does.
- While a text field has the focus, an input method such as `fcitx5` (Omarchy runs it) sends every key a second time through a virtual keyboard, so Hyprland reports it twice. Test shortcuts with it running and a text field focused as well.
- Hyprland fires no release binding for keys that were down when their keyboard goes away, such as the virtual one of `fcitx5`. Before trusting a remembered key, ask `hl.is_key_down`. It still says yes inside the release binding of that key.
- `hyprland_session.lua` must not start with a comment: hyprctl reads `--` as a flag.
- GNOME: Mutter handles key and button events before any filter of an extension, so `Clutter.Event.add_filter` sees nothing while a Wayland app is active. Use the signals of the keymap and the cursor tracker.
- GNOME: a running session keeps the old extension until the next login, also after an update. When the D-Bus interface changes, raise `PROTOCOL` in `extension.js` and `gnome_shell.cpp` together.
- GNOME: `gnome-shell` turns every extension off while the screen is locked. `GnomeShell` then waits for its name to come back.
- GNOME: `Clutter.get_default_backend` is gone in GNOME 51; `seat.js` has the way that works in both. Run the GNOME tests on each new version of Ubuntu before adding it to `shell-version`.
- GNOME: GTK 4.24 (Ubuntu 26.10) loses every second change of its primary selection, so after a drag the app may offer nothing. `ClipboardMonitor::selectionVanished` then has the extension press Ctrl+Insert.
- GNOME: `QScreen::availableGeometry` starts at a scaled place only some of the time. Use `GnomeShell::workArea`, which the extension tells.
- GNOME: a window exactly as large as the screen counts as a fullscreen app, also one it does not manage. The panel then hides, and a notification under the pointer takes the keyboard. `OverlayWindow` therefore stays one line smaller.
- X11: `setMask` also cuts off what is drawn, as on Windows. Qt turns it into real pixels once, so `OverlayWindow` sets it again when the scale changes.
- The GNOME tests publish the scale themselves (`publish_scale.py`): in a container the service that does it hangs. Keep the pointer out of the top left corner there, since that opens the overview.
- Remove bindings through their handles, as `clippie.stop()` does. `hl.unbind(key)` also removes the user's own binding on that key.
- A layer surface shown before it has a size ends the app. `Main.qml` sets `visible` in `Component.onCompleted`. The offscreen tests cannot catch this, so also start the app on Hyprland after changing a window.
- A hidden layer surface comes back on its old monitor after `setScreen` alone. Tell LayerShellQt the screen too, as `OverlayWindow::moveToScreenOf` does.
- Pairing: the other side's number counts only after our own commitment went out, or it can pick one that forges the code. When changing the protocol, test it with the `Attacker` in `sync_tests`, not only with two honest devices.
- Pairing: the rest after a failed request (`RefusalRestMs`) counts for everyone, also when no question was shown. It stops someone in between from trying until two codes are equal, so never make it depend on the address or the message. The question itself waits 90 seconds, but the steps before it only `RevealLimitMs`, or a silent stranger keeps everyone else away.
- Ids, names, kinds, bar sides and colors in discovery packets can be faked. Never send anything because of one alone; check `peerId()` after the handshake. They can also come without end, so `DeviceFinder` reads only some at a time.
- Omarchy's firewall drops broadcasts, also those from this computer itself. `DeviceFinder` therefore also calls on `127.255.255.255`, which the tests rely on.
- Windows: `windeployqt` leaves out Qt's OpenSSL plugin and DLLs, and a missing one shows no error until the first connection. `installer_test.ps1` checks it.
- The sync protocol exists twice: `src/sync/` and `android/.../sync/`. Change both, and run `bin/test` and `bin/android test`.
- The Arch package is built with Omarchy's packages, which are older than Arch's. A program does not start with an older Qt than it was built with, so `PKGBUILD` also makes `pacman` refuse that. `pacman -U` may instead upgrade only Qt or glibc, which can break the desktop, so `Updater` asks it first what it would do.
- After an update on Linux, the new Clippie may only start once the old one is gone. Otherwise it hands its command to the old one and quits.
- A text Clippie placed can be reported more than once: Omarchy's clipboard history puts a dropped text back with `wl-copy`, as if it were copied again. `ClipboardMonitor` therefore ignores the texts it placed for `PlacedTextMs`, not just one report. Two devices that each send such a text back share it without end.
- Android: only the screen with focus and the active keyboard can read the clipboard, and reading it elsewhere gives nothing, without an error. Writing always works.
- Android: the preview of a new copy is recognised by its view name (`clipboard_ui`), since its window has no title. A second copy while it shows gives no event, so `CopyWatcher` looks again when it closes. On Android 17 the selection menu belongs to the system and reports no taps.
- Android: `CopyWatcher` reads the clipboard by taking the focus with an invisible window. Without `FLAG_ALT_FOCUSABLE_IM` that could close the keyboard the user is typing on.
- Android: what Clippie places on the clipboard has the label `Clippie`. That is how it recognises its own copies, so they are not sent around again.
- Android: the system draws a bar of its own below a keyboard, higher than the usual navigation bar. Without room for all system bars, the bottom keys end up under its back button.
- Android: since Android 12, a touch does not reach the app below another app's window that ignores touches, unless that window is see-through enough. `CopyArrival` therefore uses `maximumObscuringOpacityForTouch`.
- Android: before Android 12, windows of other apps cannot be hidden. A button that adds a device therefore needs `CoveredTouches`. On Android 10 the edge handle counts as covering too, so it stays away while Clippie is on screen.
- Android: many phones drop broadcasts unless the app holds a `MulticastLock`, and then a search finds nothing. The emulator may not show this. `Clippie.kt` holds it only while the app is on screen or sending.
- Android: the newest Compose may need a newer SDK than the installed one. `checkDebugAarMetadata` tells which.
- When testing live with injected keys, first check that your own test window is active. Otherwise the keys reach whatever the user is doing.
