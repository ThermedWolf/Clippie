import Clutter from 'gi://Clutter';
import GLib from 'gi://GLib';
import * as Main from 'resource:///org/gnome/shell/ui/main.js';

import {seat} from './seat.js';

const HELD_KEYS = Clutter.ModifierType.CONTROL_MASK | Clutter.ModifierType.MOD1_MASK
    | Clutter.ModifierType.SHIFT_MASK | Clutter.ModifierType.MOD4_MASK;
// How long the user may keep the shortcut keys down before a paste is given up. Together with
// CopyByAppLimitMs in clipboard_monitor.cpp.
const RELEASE_LIMIT_MS = 10000;

// Puts text into the active window. It stops when the user goes to another one: a
// password must not end up there.
export class Paster {
    constructor() {
        this._keyboard = seat().create_virtual_device(Clutter.InputDeviceType.KEYBOARD_DEVICE);
        this._waiting = new Set(); // Each ends a wait early.
    }

    destroy() {
        for (const stop of [...this._waiting])
            stop();
        this._keyboard = null;
    }

    // Whether a text field has the keyboard and takes text from an input method. Apps on
    // XWayland never do.
    canType() {
        return Boolean(Main.inputMethod.currentFocus);
    }

    // As an input method does it: keys would mix with the shortcut keys the user holds.
    async type(text, delay) {
        const window = this._activeWindow();
        const letters = [...new Intl.Segmenter().segment(text)].map(part => part.segment);
        for (const letter of letters) {
            this._stayIn(window);
            if (!this.canType())
                throw new Error('No text field');
            Main.inputMethod.commit(letter);
            await this._wait(delay);
        }
    }

    paste(terminal) {
        const held = terminal ? [Clutter.KEY_Control_L, Clutter.KEY_Shift_L] : [Clutter.KEY_Control_L];
        return this._pressTogether([...held, Clutter.KEY_v]);
    }

    // Not Ctrl+C: in a terminal without a selection that stops the running program.
    copy() {
        return this._pressTogether([Clutter.KEY_Control_L, Clutter.KEY_Insert]);
    }

    // GNOME adds the keys the user holds to every other key, so this waits until they are up.
    async _pressTogether(keys) {
        const window = this._activeWindow();
        await this._keysUp();
        this._stayIn(window);
        for (const key of keys)
            this._press(key, Clutter.KeyState.PRESSED);
        for (const key of [...keys].reverse())
            this._press(key, Clutter.KeyState.RELEASED);
    }

    _press(key, state) {
        this._keyboard.notify_keyval(GLib.get_monotonic_time(), key, state);
    }

    _activeWindow() {
        const window = global.display.focus_window;
        if (!window)
            throw new Error('No window');
        return window;
    }

    _stayIn(window) {
        if (!this._keyboard || global.display.focus_window !== window)
            throw new Error('Another window');
    }

    _wait(milliseconds) {
        return new Promise(resolve => {
            const stop = () => {
                GLib.source_remove(timer);
                this._waiting.delete(stop);
                resolve();
            };
            const timer = GLib.timeout_add(GLib.PRIORITY_DEFAULT, milliseconds, () => {
                this._waiting.delete(stop);
                resolve();
                return GLib.SOURCE_REMOVE;
            });
            this._waiting.add(stop);
        });
    }

    _keysUp() {
        const areUp = () => (global.get_pointer()[2] & HELD_KEYS) === 0;
        if (areUp())
            return Promise.resolve();
        return new Promise((resolve, reject) => {
            const keymap = seat().get_keymap();
            const finish = done => {
                keymap.disconnect(changed);
                GLib.source_remove(limit);
                this._waiting.delete(giveUp);
                done();
            };
            const giveUp = () => finish(() => reject(new Error('The keys stayed down')));
            const changed = keymap.connect('state-changed', () => {
                if (areUp())
                    finish(resolve);
            });
            const limit = GLib.timeout_add(GLib.PRIORITY_DEFAULT, RELEASE_LIMIT_MS, () => {
                giveUp();
                return GLib.SOURCE_REMOVE;
            });
            this._waiting.add(giveUp);
        });
    }
}
