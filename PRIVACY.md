# Clippie privacy policy

Last updated: 1 January 2027

Clippie is a clipboard manager for Android, Linux and Windows, made by ThermedWolf. It has no account, no advertisements, no analytics and no server of its own. The developer receives none of your data.

## What Clippie keeps on your device

Clippie keeps a history of what you copy: texts, images and, on a computer, where copied files are. It also keeps your settings and the names and keys of the devices you added.

The history is saved encrypted. If your system offers no place to keep the key (a keyring on Linux, the Keystore on Android), texts are saved unencrypted and images are not saved. Files received from other devices are not encrypted, and are removed after 24 hours (or the next time Clippie runs, when it was not running then) or when you clear the history.

## What leaves your device

- **Your own devices.** What you copy is sent to the devices you added, directly over your local network and encrypted. Files are sent only when you turn that on. Private copies, such as passwords marked by a password manager, are sent only when you turn that on.
- **Friends' devices.** A friend's device gets only the copies you choose to send to it. It also sees your device's name, kind, where its bar is and its highlight color.
- **Other devices on your network.** While your device can be found, others on the same network can see its name, its kind, where its bar is and its highlight color, along with a random ID of your device and its IP address. You can turn this off in the settings. Your device then still announces its ID and IP address while you have added devices or are searching for one, but not the rest.
- **Update checks.** The Android app from Google Play does not check for updates. Other versions of Clippie ask GitHub whether there is a newer release. GitHub then sees your IP address, as with any visit to a website. Nothing about you or your copies is sent. See [GitHub's privacy statement](https://docs.github.com/en/site-policy/privacy-policies/github-general-privacy-statement).

Nothing else is sent anywhere.

## The Android accessibility service

The service is off until you turn it on in Android's settings. It notices that you copied something, by the preview Android shows of a new copy or by a tap on a button such as "Copy". Clippie then reads the clipboard, saves the copy and sends it to your own devices. A password that the app did not mark as private is treated as any other copy. A copy marked as private is never saved on Android, and is sent only when you turn that on. It does not keep or send anything else it can see on your screen.

## Removing your data

Clear the history in Clippie, or uninstall the Android app, which removes its history, settings and devices. On a computer, remove the folders with Clippie's data and settings; the [README](README.md#your-data) tells where they are. On Linux, the key of the history stays in your keyring until you delete it there. Copies you sent to another device stay there until they are cleared on that device.

## Children

Clippie is not directed at children.

## Changes and contact

Changes to this policy appear on this page. For questions, [open an issue on GitHub](https://github.com/ThermedWolf/Clippie/issues).
