# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

Clippie is a clipboard manager: a thin bar at an edge of the screen, driven by global shortcuts (`Ctrl+Alt` by default). Qt Quick front end, C++20 core. It works on Hyprland, GNOME (Ubuntu) and Windows, and `android/` holds a separate Kotlin app that speaks the same sync protocol. `README.md` has the features, shortcuts and roadmap.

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
bin/install                                      # install into ~/.local, unless pacman has it (or: bin/install <prefix>)
bin/package                                      # Arch package of the last commit, in ~/.cache/clippie-package

bin/ubuntu                                       # Ubuntu package, built and tested in a container, in ~/.cache/clippie-ubuntu
bin/ubuntu test                                  # use that package in a GNOME session without a screen

bin/android                                      # build the Android app; also: test, lint, install, play, key

# Run without the real history, settings and devices:
XDG_DATA_HOME=$(mktemp -d) XDG_CONFIG_HOME=$(mktemp -d) ~/.cache/clippie-build/clippie
```

Build output goes to `~/.cache/clippie-build` (override with `CLIPPIE_BUILD_DIR`), never into this folder: Syncthing shares it between machines.

## How it fits together

`src/main.cpp` creates every object, connects them, and hands them to `src/qml/Main.qml` as required properties. The parts don't know about each other, so follow a feature from there.

- `src/core/` has no platform code. `BarController` is the state machine (Strip, Buttons, Question, Row, Grid, Share) behind hover and arrow keys. `HistoryModel` shows what `HistoryStore` (SQLite) and `PrivateCopies` (memory only) hold, by time, and delays a clear so it can be undone. The saved texts and images are encrypted (`HistoryCipher`); `historyKey` in `src/platform/` keeps the key in the keyring or with DPAPI, and Android wraps its own with the Keystore (`KeyWrapper`).
- `src/platform/` talks to the desktop. `Shortcuts` and `TextPaster` are the shared parts; the `hyprland_*`, `gnome_*` and `windows_*` files hold a subclass of each. CMake builds the ones for Linux or for Windows, and `main.cpp` picks between Hyprland and GNOME when it starts.
- `src/sync/` shares copies between devices. `DeviceSync` is the coordinator: pairing, the user's devices and what to send. `DeviceFinder` (UDP broadcast) and `PeerConnection` (TLS) do the networking.
- `src/qml/` is layout and animation. Every color, size, radius and duration comes from `Tokens.qml`.

**Shortcuts on Hyprland** run inside the compositor. `HyprlandShortcuts` sends `hyprland_session.lua` to Hyprland through `hyprctl eval`. The script adds the bindings and reports back with `hl.dsp.event(...)`, which arrives on Hyprland's `.socket2.sock` as `custom>>clippie:<message>`. A config reload wipes the script, so it is sent again on `configreloaded`.

**On GNOME** an app gets no global shortcuts, cannot type in another app, and on Wayland cannot place its windows or see the clipboard in the background. So Clippie runs on XWayland there (`chooseWindowSystem`), which solves the last two, and `share/gnome` holds an extension for the others. `GnomeShell` talks to it over D-Bus; `extension.js` has the interface. `KeyGrabs` takes keys, `HeldKeys` follows holding and dragging, and `Paster` types through GNOME's input method or presses Ctrl+V.

Clippie's windows are ones GNOME leaves alone (`BypassWindowManagerHint`), and those never get the keyboard. While the bar or history needs keys, the extension takes the arrows, Enter and Esc from the app, and `GnomeShell` hands them to the window as key events. `OverlayWindow` hides itself behind fullscreen apps, which the extension reports.

**Shortcuts on Windows** come from a keyboard hook on its own thread (`WindowsShortcuts::Hooks`). `ChordTracker` in `src/core/` decides what a key means and has no Windows code, so it is tested everywhere. The mouse hook exists only while the shortcut keys are held.

**The bar's side** is `Settings::barSide`, a `Qt::Edge`. `BarController::setSide` decides what each arrow means there, and `Dock.qml` where things go in QML: ask it (`upright`, `placeX`, `placeY`) instead of comparing edges. On the left and right the buttons show only their `Symbol.qml`; elsewhere only History has one, in front of its text.

**Arrow keys on the hovered bar:** hovering does not take the keyboard, or it would swallow what the user types when the pointer rests at the edge. `Shortcuts::setCaughtArrows` catches only `BarController::usedArrows()` while the buttons show: all but the one towards the bar's own edge (disabled bindings on Hyprland, the hook on Windows). After moving along the buttons the bar takes the keyboard, for Enter and Esc. `BarController::toggleButtons` (Ctrl+Alt+Down) starts there, since no pointer has to be on the bar.

**Settings** are one object, `Settings`, that saves each change at once and emits a single `changed`. QML binds to it directly; `applySettings` in `main.cpp` passes the rest on to the shortcuts, paster and translator. The held keys and the keys that open the bar and the history are parameters of `clippie.start(...)` in the Lua script. `ShortcutKeys` lists the keys that can open something, with their name, Qt key, Windows key and Linux keycode; `KeyPicker.qml` lets the user press one.

**Translations:** English text is the key into `src/i18n/nl.json`. `core_tests` fails when a marked text has no Dutch, or the catalog has a leftover. C++ classes keep a problem as marked English and translate it in the getter, so it follows a language switch.

**Reading the clipboard:** `ClipboardMonitor` asks a `ClipboardReader`, and `found()` answers later. There is one for Wayland (a connection and thread of its own, over `ext-data-control`), one for X11 (GNOME) and one that uses Qt (Windows and the tests). All three hand a `CopySource` to `CopyReader::read`, which decides what to read and how much. A newer copy ends the reading of an older one. What Clippie places itself carries `application/x-clippie` when it is an image, so it is not read back.

**Images** are a `ClipImage`: the PNG, its size and a small preview. `HistoryStore` keeps both encrypted in the table `images`, each tied to its row and column by the label of `HistoryCipher`. QML loads a preview through `ImagePreviews` (`image://copies/<id>`) only for cards on screen. A paste of an image goes through the clipboard and flies as a card.

**Files** are a `ClipFiles`: their paths and their size together. `HistoryStore` keeps that as a list of URLs in the column of the text, and the table `files` marks which copies are files, so an older Clippie sees their places as text. `LocalFiles` asks the system for the size when they are copied, and before a paste whether they are still there; the paster leaves out those that are gone and says so.

**Pasting** starts as soon as the digit goes down, with Ctrl+Alt still held. The paster picks a method for the active window: type the letters, or place the text on the clipboard and send Ctrl+V (Ctrl+Shift+V in terminals). The held keys must not reach the app, or typed letters would be shortcuts. On Hyprland the compositor presses each key itself (`send_key_state`), with only the modifiers it is told. `HyprlandKeys` finds the key of each letter in the keymap of the active window; a text with a letter that is not on the keyboard is pasted. On Windows the hook tells the app that the keys went up (`hideModifiers`) and keeps their real release from it.

**Holding the shortcut keys** for `Shortcuts::HoldMs` gives `keysHeld`, unless the pointer moves or another key is pressed; `keysReleased` ends it. The keys for sharing give `shareKeysHeld` at once, also while the pointer moves, and end the same way. A digit gives `pasteRequested` when it goes down, which starts the paste and its animation together. The Lua script does the timing on Hyprland, since only the compositor knows the pointer's place there, and `WindowsShortcuts` does it with a timer. `KeyHints.qml` draws the pop-up and the flying paste in one window that covers the screen, so a paste can fly out of the pop-up. On Windows, when pastes fly as cards, `WindowsField::Finder` looks up the text cursor or input field as soon as the keys go down, on its own thread. `pasteRequested` waits at most 100 ms for that and otherwise aims at the window.

**Flying copies and pastes** have two styles, `Settings::copyStyle` and `pasteStyle`. `CopyFlight.qml` is the window for a copy and loads `CopyLetters.qml` or `CopyCard.qml`; `KeyHints.qml` shows a paste as `FlyingLetters.qml` or `PasteFlight.qml`. Each of these starts as soon as it exists and ends with `landed`. `FlightPreview.qml` plays the same ones as examples in the settings. `LetterPlaces` in `src/core/` guesses where each letter is from the text and the dragged area.

**A copy from another device** is shown by `CopyArrival.qml`. It draws the sender with `DevicePicture`. It has its own window, docked like the bar, because on Windows the bar's input mask would cut off anything drawn below the panel. While the history is open the card is at its right side (left when the bar is at the right edge). The bar, or the border of the history, stays lit for as long as the card is there.

**Drag to copy:** `dragStarted` comes with every press, also a click. `dragMoved` follows once it is really a drag, and starts the `CopyPulse` on the bar; `dragEnded` always ends it. On Linux it sends no keys: the app under the pointer publishes its primary selection, and `ClipboardMonitor` copies that if it changed during the drag. Windows has no such thing, so there Clippie hides the held modifiers from the app, lets it select, and then sends Ctrl+C (Ctrl+Insert or Ctrl+Shift+C in terminals).

Terminals ignore a drag with Ctrl+Alt held, so on Hyprland the script takes that press while a terminal is active, and passes it on with Shift (or without any key where Shift extends the last selection). With `copyEveryDrag` on, plain drags are reported too. Windows then keeps its mouse hook all the time, and sends the copy keys only when the drag started over text or in a terminal.

**Device sync:** each device has its own key and self-signed certificate (`device.pem`); its id is the certificate's fingerprint. Each device also tells its kind (desktop, laptop or phone), where its bar is and its highlight color, only for its picture. The side and the color are in the discovery packet and in a `bar` and a `color` message, sent after the handshake and at each change. An older Clippie ignores them; one that says nothing gets its bar at the top, in the highlight color of the device that draws it. Discovery packets prove nothing, so `DeviceSync` trusts only the id that the TLS handshake proves. Both sides start with `hello`; the pairing messages are `commit`, `number`, `reveal`, then `accept` from both sides, or `decline`. `ClipboardMonitor::textCopied` is shared as one message (`copy`) (and `privateTextCopied` when the user allows it; that signal also feeds the history, so `main.cpp` checks the setting before sharing), and received copies are placed with `setTextWithoutSaving` (private ones with `setPrivateText`), so nothing goes around in circles. `sync_tests` runs several `DeviceSync` objects over real connections in one process.

**Friends' devices** get only what the user sends to them. In `DeviceSync` they are ordinary devices with `isFriend` set, in a list of their own (`friends()`): `share`, `shareImage`, `shareFiles` and `sharePrivate` skip them, and `sendTo`, `sendImageTo`, `sendFilesTo` and `sendPrivateTo` reach just one. Pairing asks with `befriend` instead of `commit`, and only a device that says `friends` in `hello`. They are saved as `friend-<id>`. On the desktop, `Shortcuts::shareRequested` opens the mode Share of the bar: `SharePicker` holds a snapshot of the copy, `ShareView.qml` shows it, and a digit picks the device, both with the keys held (the same shortcut again) and without. `main.cpp` sets the share keys only while there is a friend.

**Images and files between devices** are too large for one message. Each device has a `LargeCopySender` and a `LargeCopyReceiver` for it in `DeviceSync`. The sender announces a copy (`large`, with its size and the names of files), the receiver answers `next` for each `part`, and at the end `confirm`; `refuse` and `stop` end it early. `FilesReader` reads the files on a thread nobody waits for, since a disk can hang. `ReceivedFiles` keeps them in the folder `received`, under a name that starts with when they arrived. `DeviceSync::copiedHere` marks what is still arriving as overtaken, so it only goes into the history. The switch for files is in `Settings`, and `main.cpp` checks it.

**Updates:** `Updater` asks GitHub for the latest release at the start, and `UpdateQuestion.qml` shows its question in the bar. `Release` picks the file by the end of its name, so keep the names in `.github/workflows/release.yml` as they are. On Linux `pacman` or `apt` installs it through `pkexec`, and `main.cpp` starts the new Clippie after everything of the old one is gone. On Windows the installer quits Clippie and starts it again (`/RELAUNCH=yes`). On Android, `update/Updates` only downloads, and not at all in the `play` build type (`BuildConfig.UPDATES_ITSELF`).

**The Android app** (`android/`, Kotlin and Compose) shares no code with the desktop. `Clippie.kt` creates and connects every part, as `main.cpp` does here.

- `sync/` is a port of `src/sync/` and has no Android code in it, so its tests run on the computer. `bin/android test` also builds `tests/sync_peer.cpp`, which runs the desktop's own `DeviceSync`, and `DesktopTest` pairs and shares with that.
- `copies/` has the images and files. `OtherApps` reads them from another app, with a limit on size and time; `ImageReader` checks and converts images; `CopyProvider` gives them to the app the user pastes in. `ReceivedFiles` keeps files from other devices, and `StartReceiver` removes them after a day.
- `history/HistoryStore` keeps each image as an encrypted file, with its preview in the database.
- `background/BackgroundService` runs only while there is work: receiving copies, showing the edge handle, or sending a copy (20 seconds, and longer while an image or file is on its way). `Clippie.Reason` tracks why the connections are open.
- `background/CopyWatcher` is the accessibility service that notices copies in other apps. It, the keyboard and Clippie's own screens all save through `Clippie.saveNewCopy`, which takes each copy once.
- `ui/ThemeColors.kt` makes a whole color scheme of the background and highlight color the user picked, in the steps of `Tokens.qml`, and keeps every text readable. `HandleColors` does it for the edge handle and `CopyArrival`, which are not Compose.
- `ui/Tabs.kt` has the tabs, in the style of aDash. The settings are grouped in `SettingsPage.kt`; put a new one in the group it belongs to.
- `copies/FriendSender` sends one copy to a friend's device. It waits a moment for the connection first, since a text that waited arrives as a late one. `quick/FriendShortcuts` puts each friend in Android's share menu and in the menu of Clippie's icon; `SendToFriendActivity` and `SendCopiedActivity` are what those open.
- `quick/` has the small screens over another app, the Quick Settings tiles and the edge handle. `CopyArrival` shows a received copy there, like `CopyArrival.qml`, but only while the handle is on screen. `DeviceDrawing` in `ui/` draws the device, for that card and for the devices page. `keyboard/` is the keyboard with copies.

**The bar's window keeps one size** and only the panel inside it animates. `OverlayWindow.inputArea` limits which part takes the pointer.

**Releases** are built by `.github/workflows/release.yml` when a `v*` tag is pushed; `README.md` has the steps.

**Windows builds** run on GitHub (`.github/workflows/windows.yml`), which builds the installer (`share/windows/clippie.iss`) and tests it with `tests/installer_test.ps1`. `windows_tests` starts the real `clippie.exe` and presses real keys, so it needs a desktop and nobody typing.

@AGENTS.md
