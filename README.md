<img src="share/clippie.svg" alt="" width="96">

# Clippie

A clipboard manager for Linux, Windows and Android: a thin bar at the edge of your screen that keeps the texts, images and files you copy within reach. Texts and images also appear on your other devices.

Everything below works on Hyprland, Windows and Ubuntu, with a few [differences on Ubuntu](#ubuntu). The [Android app](#on-your-phone) works a little differently.

## What works now

- Every text you copy is saved, up to 500 copies. Copying the same text again moves it to the front.
- Copied images, such as screenshots, are saved as well, with a small preview. An image can be up to 25 MB and 50 megapixels. The whole history takes up to 1 GB; after that the oldest images are removed first. Hidden notes in an image, such as the name of the program that made it, are not kept.
- Copied files are saved as well, by name, size and place only. Clippie never copies what is in them, so a file of any size can be pasted, as it is at that moment. When it was moved or deleted, the bar says so. In a terminal you get the paths, quoted. Files that you cut are not saved.
- Hover the bar for its buttons: History, Pause saving, Clear history (with undo) and Settings.
- Browse your copies in one row or a larger grid, and paste one into the app you were using.
- Hold `Ctrl+Alt` and drag over text to copy it. A light in your highlight color moves over the bar until you let go, and then the letters fly up from the text and the bar eats them one by one. The settings can make every drag over text copy, without holding the keys; that is off by default.
- Hold `Ctrl+Alt` for a quarter of a second and a pop-up shows your five latest copies with their numbers, and what else you can press. It stays away when you move the pointer, so it is never in the way of a drag. You can turn it off in the settings.
- A paste flies in letter by letter while it is typed, from its card in the pop-up or from the bar, to the middle of the window. A private copy shows only its number.
- Instead of letters, a copy or a paste can fly as one card. On Windows, a pasted card goes to the text cursor or the input field if the app tells where that is.
- Short single lines are typed out letter by letter. Multi-line or long text, and anything going into a terminal, is pasted at once.
- Copies that an app marks as private, as password managers do, are never saved to disk. On a computer they stay in the history until Clippie closes, up to 50, shown as dots with their length and time. Pasting one works as usual, and clears it from the clipboard after 30 seconds. In the settings you can hide the length, or not keep private copies at all.
- Private copies are not shared, unless you turn that on: for all your devices, or only some. The other device does not keep them, and clears them from its clipboard after 30 seconds. Clippie cannot recognise a password without that mark, such as one copied from a text file.
- What you copy on one of your devices appears on the others by itself: texts and images. Copied files are only sent when you turn that on. On a computer, a small picture of the sending device drops out of the bar when a copy arrives, or slides into the side of the history when that is open. The picture shows the bar where that device has it, in the highlight color of that device.
- For a device that should not get everything, usually someone else's, there are [friends' devices](#friends-devices): you send them one copy at a time.
- The bar follows the colors of your Omarchy theme, of Windows or of Ubuntu, or uses colors you pick.
- The bar sits at the top, left, right or bottom of the screen. At the left and right it is a little thicker, and its buttons are icons without text. Elsewhere only History has an icon, in front of its text.
- In the settings you can also turn off each animation, pick its style from moving examples, change the shortcuts, choose Dutch or English, start Clippie when you log in, see which version is installed, and quit it.

These are the default shortcuts. The keys you hold, for pasting and for sending to a friend, and the keys that open the bar and the history can be changed.

| Shortcut | Action |
|---|---|
| Hold `Ctrl+Alt` and drag | Copy the selected text on release |
| Hold `Ctrl+Alt` | Show the latest copies and what to press |
| `Ctrl+Alt+1` … `9` | Paste the most recent copy, the second most recent, and so on. You can keep the keys held for the next one |
| Hold `Ctrl+Shift+Alt` | Show the latest copies to send to [a friend's device](#friends-devices), at once |
| `Ctrl+Shift+Alt+1` … `9` | Send that copy to [a friend's device](#friends-devices): press the number of the device, with or without the keys still held |
| `Ctrl+Alt+↓` (Ubuntu: `Ctrl+Alt+Space`) | Open or close the bar |
| `Ctrl+Alt+V` | Open or close the history |
| `←` / `→` | Select a newer or older copy |
| `↓` | Show more copies, then move down |
| `↑` | Move up, back to one row, then close |
| `Enter` or click | Paste the selected copy |
| `Esc` or click elsewhere | Close |

With the pointer on the bar, `←` and `→` move along its buttons, `↓` opens the history or the settings, and `Enter` presses the button. Everything else you type still goes to your app until you press one of those arrows. Opened with its shortcut, the bar takes the keyboard at once, and `Esc`, the shortcut again or a click elsewhere closes it.

That is for a bar at the top. Elsewhere the arrows turn with it: the arrow away from the bar opens the history and shows more, the one towards it goes back, and the other two move along the buttons and copies.

## On your phone

A phone has no bar and no shortcuts, and Android only lets the app on screen or the active keyboard read the clipboard. So the Android app has other ways in and out.

**What you copy on your computers**, texts and images, is on the phone's clipboard by itself, ready to paste. That needs a silent notification and some battery; turn it off in the settings, and Clippie catches up when you open it.

**To save a text on the phone**, and send it to your computers:

- Turn on **Save what you copy automatically**, and copy as usual. Clippie asks this at its first start, and you can change it in the settings. On some phones, Android lists it under **Downloaded apps** or **Installed apps**. Android then warns that Clippie can see your screen. Clippie uses that only to notice a new copy: by the preview Android shows of it, or by a tap on a button such as "Copy". Android may say each time that Clippie pasted from your clipboard. If you copy several texts within a few seconds, it may only save the first and the last. A password is saved and sent like any other text if the app it came from does not mark it as private.
- Without that, Clippie saves your latest copy when you open it or its history.
- Or select it and choose **Save in Clippie** in the menu, or use **Share**. Some apps hide the menu entry.
- Or tap **Save what I copied** in Quick Settings or in Clippie's notification, for a copy that was missed.

**Images** go the same ways: copy one, or share it and choose **Save in Clippie**. Clippie takes PNG and JPEG images of up to 25 MB and 50 megapixels. It turns a photo into a PNG without its notes, such as the place where it was taken, and makes one of more than about 12 megapixels smaller.

**To send files or the original photo** to your computers, share them and choose **Send to your devices**, or copy them. First turn on **Send files to your devices** under **Your devices**. They are not kept in the history of the phone. Files from your computers are, for 24 hours: paste them, or tap the share button on their card to keep them somewhere.

**To send something to a friend** whose device you added, see [Friends' devices](#friends-devices).

**To paste an older copy:**

- **Clippie keyboard**: shows your copies instead of letters, and a tap types one into the app. An image or file goes in directly when the app allows it, and onto the clipboard otherwise. It also saves what you copy while it is open. **Letters** brings back your own keyboard.
- **Clippie history** in Quick Settings: shows your copies over the app you are in. A tap copies one, and you paste it yourself.
- **Handle at the edge of the screen**: a thin strip. Tap it to open Clippie, or pull it for your copies over the app you are in. Hold it to move it, also to the other side. When a copy arrives, a small picture of the sending device slides out of it.
- Or open Clippie itself.

The settings show which version is installed.

The app follows the colors of your phone, or uses a background and highlights you pick in the settings, under **Appearance**.

Saving automatically, the keyboard, both buttons and the handle are off until you turn them on in the settings. Texts longer than 200,000 characters are not kept on the phone. After 30 seconds a password from another device is cleared from the phone's clipboard, together with anything you copied after it: Clippie cannot see that from the background.

## Your devices

1. Open **Settings** on one device and go to **Devices**. It lists the devices on your network that run Clippie.
2. Choose **Add** next to one, and then **It is mine**. Its bar then asks whether to accept, and both screens show a code.
3. If the codes are the same, choose **Accept** there and then **Yes, add it** on the first device, which also tells once more what the other one will get. From then on, both devices share what you copy.

If the codes differ, or the other device asks nothing at all, someone else on the network is pretending to be it: choose **Decline** or **Cancel**.

Each device has its own switch to stop syncing, in both directions, and **Remove** ends it on both sides. A device that was off gets the last 9 texts it missed in its history, and the last 9 images up to 50 MB together. Clearing the history on one device leaves the others as they are.

**Send copied files to your devices** is off until you turn it on in the settings, under **Devices**. It is for devices that are connected at that moment, up to 100 MB and 500 files per copy, without folders. The other device keeps them for 24 hours, or until you clear its history: paste them somewhere to keep them. Both need a Clippie that knows images and files; an older one gets only texts.

### Friends' devices

A friend's device gets only the copies you send to it, and you get only what your friend sends to you. Add it in the same way, but choose **It is a friend's**. Both devices then stay linked until one of you removes the other. Both need a Clippie that knows friends' devices.

**On a computer**, hold `Ctrl+Shift+Alt`: your latest copies show with their numbers. Press the number of the one to send. That copy appears on the left and your friends' devices on the right: press the number of a device, click it, or use the arrows and `Enter`. The shortcut does nothing until you have added a friend's device. You can change its keys in the settings.

**On a phone:**

- In the share menu of any app, your friend's device is among the suggestions, under its own name. Android decides which suggestions it shows, so it may take a few times to appear in front. **Send to a friend** is always there, also in the menu of selected text.
- In Clippie's history, tap the arrow on a copy.
- Hold Clippie's icon and tap your friend's device to send what you copied last.

What arrives is on your friend's clipboard at once, and in the history. A card names the device it came from. On a phone without the edge handle, a short message does.

It works while you are on the same network. A text or image for a friend who is away waits, up to the last 9 of each, and arrives in their history once you are both on the same network again. It does not wait after Clippie stops. Files and private copies are only sent to a device that is there. Because you pick each copy yourself, private ones have no switch here: the other device does not keep them, and clears them after 30 seconds.

### Network and firewall

Finding and connecting uses port 47653 (TCP and UDP) on your local network, so a firewall must allow it on every device. Clippie takes care of that at its first start:

- **Linux with `ufw`**, such as Omarchy: when the port is closed, the bar asks whether to open it. That needs your password. It opens only for addresses that home and office networks use: `10.0.0.0/8`, `172.16.0.0/12`, `192.168.0.0/16` and `169.254.0.0/16`. After **Not now**, you can still do it in the settings, under **Devices**. If Clippie 1.0.0 or older opened the port, that wider rule stays until you remove it.
- **Windows** asks by itself: allow Clippie on private networks.

With another firewall, open the port yourself. To do it by hand with `ufw`, run this for the addresses your network uses:

```bash
pkexec ufw allow from 192.168.0.0/16 to any port 47653 comment clippie
```

## Install

### Windows

Run `ClippieSetup` from the latest [release](https://github.com/ThermedWolf/Clippie/releases/latest). It needs no administrator rights. It is not signed, so Windows warns about an unknown publisher: choose **More info**, then **Run anyway**.

- Only the left `Alt` key counts, so `AltGr` keeps typing characters such as €.
- Windows keeps Clippie's shortcuts out of apps that run as administrator.

### Ubuntu

Needs Ubuntu 26.04 or newer, with its usual GNOME desktop.

1. Download the file that ends in `_amd64.deb` from the latest [release](https://github.com/ThermedWolf/Clippie/releases/latest).
2. Install it from the folder it is in:

   ```bash
   sudo apt install ./clippie_*_amd64.deb
   ```

3. Start Clippie from the app menu.
4. Log out and in again, once. GNOME only then finds the extension that came with Clippie.

GNOME gives an app no global shortcuts, so that extension does it. Clippie turns it on by itself at the first start, and it does nothing while Clippie is not running. Check it with `gnome-extensions info clippie@thermedwolf.github.io`, which must say `State: ACTIVE`.

What is different from the other systems:

- `Ctrl+Alt+Space` opens the bar, because GNOME uses `Ctrl+Alt` with the arrow keys for workspaces. You can pick another key in the settings.
- Text is typed while you still hold `Ctrl+Alt`. A paste of several lines, into a terminal, or into an older app that runs on XWayland arrives when you let go of the keys.
- In a terminal, dragging with `Ctrl+Alt` held selects a rectangle, because GNOME's terminals do that with `Ctrl`.
- The open bar and history take only the arrow keys, `Enter` and `Esc`. Everything else you type goes to your app.

| Problem | Cause and solution |
|---|---|
| The bar asks to log out and in again | GNOME has not found the extension yet, or still runs the one from before an update. Log out and in. |
| Shortcuts stop after you installed a newer Clippie by hand | The old one is still running, and the extension only answers the installed one. Quit Clippie and start it again. |
| The bar says that the extension is turned off | Clippie turns it on only once. Run `gnome-extensions enable clippie@thermedwolf.github.io`, or use the Extensions app, which is in the package `gnome-shell-extension-prefs`. If that does not help, all extensions may be off: see the last row. |
| The bar says that this version of GNOME is not supported | The extension may not support that GNOME version yet: `gnome-extensions info clippie@thermedwolf.github.io` says `OUT OF DATE`. Update Clippie. |
| Shortcuts do nothing, and the extension is `INACTIVE` | Extensions may be turned off as a whole. Run `gsettings set org.gnome.shell disable-user-extensions false`, or use the Extensions app. |

### Omarchy and Arch Linux

Download the file that ends in `.pkg.tar.zst` from the latest [release](https://github.com/ThermedWolf/Clippie/releases/latest) and install it with `sudo pacman -U <file>`. Or build it yourself:

```bash
bin/package    # builds and tests a package, then prints the command that installs it
```

`pacman` then installs what Clippie needs, updates it, and removes it with `sudo pacman -R clippie`. After an update by hand, run `clippie --quit` and start it again. Building needs `base-devel`, `cmake` and `ninja`.

### Android

Needs Android 10 or newer. Download the `.apk` from the latest [release](https://github.com/ThermedWolf/Clippie/releases/latest) on your phone and open it. Android asks once whether that app may install others.

Or build it on a computer with the Android SDK, and connect the phone with USB debugging on:

```bash
bin/android install
```

Android only updates an app that is signed with the same key. `bin/android key` makes your own, free of charge, and asks for a password. It goes into `~/.local/share/clippie-android-key`, outside the project, together with that password, so keep a copy of that folder somewhere safe. Without a key of your own, the app is signed with the debug key of the computer that built it.

Changing the key means removing the app from the phone first, which also removes its history and your devices.

For Google Play, `bin/android play` makes a bundle (`.aab`) signed with your own key. That build does not look for updates, since Google Play updates it.

### Other Linux

The shortcuts and pasting need Hyprland, or GNOME 50 or newer.

Needs CMake, Ninja, a C++20 compiler, Qt 6.9 or newer, OpenSSL 3 or newer, `layer-shell-qt`, `kguiaddons`, `libsecret`, `libxkbcommon` and `wayland`.

```bash
bin/install    # builds, then installs into ~/.local with an app menu entry
```

Use one of the two: a copy in `~/.local` hides the packaged one. `bin/install` therefore stops when Clippie is installed through `pacman`.

Start Clippie from the app menu. From its first start on, it also starts when you log in; you can turn that off in the settings.

`clippie --history` opens or closes the history of the running app, so any desktop can bind a key to it. `clippie --settings` opens the settings and `clippie --quit` stops it.

## Updates

At each start, Clippie asks GitHub whether there is a newer release. If so, the bar asks whether to install it. After **Update** it downloads the file, checks that it arrived unchanged, installs it and starts again:

- **Windows**: with Clippie's own installer, which shows its progress.
- **Omarchy, Arch Linux and Ubuntu**: with `pacman` or `apt`, after your password. If the release needs newer versions of packages you have, such as Qt, Clippie changes nothing and asks you to update your system first.

After **Not now**, it asks again at the next start. A copy you built with `bin/build` or `bin/install` does not look for updates.

The Android app looks when you open it. It only downloads the new version: tap the notification to install it. The first time, Android asks whether Clippie may install apps. After an answer it waits a day before it asks again. An app you signed with another key cannot be updated this way. The Android app has moved to Google Play: an app from elsewhere says so once a day, and the one from Google Play leaves updates to the store.

## Your data

Copies go only to the devices you added yourself, directly and encrypted, without a server in between. On each device the history is saved encrypted in `~/.local/share/clippie/history.db`, which only your user account can read. On Linux its key is in your keyring (GNOME Keyring, KWallet or another Secret Service), and on Windows in `history.key` beside it, locked to your Windows account. Without a keyring the texts are saved unencrypted, and images are not saved at all. Encryption protects a copy of the file, not against programs that run as you. If the key is lost, the history cannot be read any more, and new copies are not saved: quit Clippie and remove `history.db` to start again, on Windows together with `history.key`. The key that identifies the device is beside it in `device.pem`; don't copy that file to another device.

While **Let other devices find this one** is on, anyone on your network can see the name of your computer, whether it is a laptop or a desktop, where its bar is and its highlight color, in their Clippie. With it off, only the devices you added and one you are adding get that name. With no devices of your own either, Clippie uses the network only while you search for devices in the settings, and to look for [updates](#updates). GitHub then sees your IP address, but nothing about you or your copies.

Files from your other computers are in the folder `received` beside the history. Only your user account can read it, but they are not encrypted, since other apps have to open them. Clippie never opens them itself. Together they take at most 1 GB; after that the oldest go first.

Your settings are in `~/.config/clippie/settings.ini`. On Windows these files are in `%LOCALAPPDATA%\clippie`; uninstalling leaves them there. Clearing the history overwrites the deleted text in that file. Some file systems, such as btrfs, write that in another place, so the old text can stay on the disk for a while.

On Android, the history and settings are in the app's own storage, are not part of backups, and disappear when you uninstall it. The key of the phone and the one that locks its history are in Android's keystore, which they cannot leave. If that keystore does not work on a phone, texts are saved unencrypted there, and images not at all. Files from your other devices are not encrypted. An image or file can only be read by an app you paste it in or share it with, or that may read the clipboard.

## Making a release

1. Put the new version in `CMakeLists.txt` and `share/arch/PKGBUILD`, and merge that into `main`.
2. Push a tag with that version, such as `v0.5.0`.

[GitHub](.github/workflows/release.yml) then builds the Windows installer, the packages for Arch and Ubuntu and the Android app, and publishes the release once all four are there. If a release for the tag exists already, it adds the files to that one.

The Android app needs your signing key, as two secrets of the repository. Set them once, on the computer that has the key:

```bash
base64 -w0 ~/.local/share/clippie-android-key/key.p12 | gh secret set CLIPPIE_ANDROID_KEY --repo ThermedWolf/Clippie
```

```bash
gh secret set CLIPPIE_ANDROID_PASSWORD --repo ThermedWolf/Clippie < ~/.local/share/clippie-android-key/password
```

## Roadmap

1. **Bar and history** (done)
2. **Copy and paste** (done)
3. **Settings** (done)
4. **Windows** (done)
5. **Device sync** (done)
6. **Android** (done)
7. **Ubuntu** (done)
8. **Images and files**: images and files on Linux and Windows, sharing them between devices, and Android (done)
9. **Friends' devices**: sending single copies to someone else (done)

## License

Copyright (c) 2026 ThermedWolf. [GPL-3.0-only](LICENSE): if you share Clippie or a changed version, share its source under the same license. [NOTICE](NOTICE) adds a permission to ship Microsoft's runtime files with it. The theme watching is based on Omacut ([MIT](LICENSE.omacut)). The Windows installer also contains Qt and OpenSSL; their licenses are in the `licenses` folder of the installed app.
