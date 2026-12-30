import Clutter from 'gi://Clutter';
import GLib from 'gi://GLib';
import Meta from 'gi://Meta';

import {seat} from './seat.js';

const MASKS = {
    Control: Clutter.ModifierType.CONTROL_MASK,
    Alt: Clutter.ModifierType.MOD1_MASK,
    Shift: Clutter.ModifierType.SHIFT_MASK,
    Super: Clutter.ModifierType.MOD4_MASK,
};
// AltGr counts too: with it held, the user is typing a character.
const ANY_MASK = Object.values(MASKS).reduce((all, mask) => all | mask, Clutter.ModifierType.MOD5_MASK);

// Pixels before a press counts as a drag. A click selects nothing.
const SHORTEST_DRAG = 8;
const BUTTON_CHECK_MS = 25;
// GNOME may count the press of the last shortcut key itself this much later.
const OWN_PRESS_MS = 15;
// Clippie reads the selection this long after a drag at most.
const SELECTION_SETTLE_MS = 400;

function distance(from, to) {
    return Math.max(Math.abs(from.x - to.x), Math.abs(from.y - to.y));
}

function maskOf(modifiers) {
    return modifiers.reduce((all, name) => all | MASKS[name], 0);
}

function milliseconds() {
    return GLib.get_monotonic_time() / 1000;
}

function pointer() {
    const [x, y, state] = global.get_pointer();
    return {x, y, keys: state & ANY_MASK, button: (state & Clutter.ModifierType.BUTTON1_MASK) !== 0};
}

// Follows holding the shortcut keys and dragging. GNOME tells an extension when the held
// keys change and when the pointer moves, but nothing about buttons. So the button is
// looked at when the pointer moves, and with a timer only while it is down.
export class HeldKeys {
    constructor({modifiers, shareModifiers, everyDrag, holdMs, pointerSlack}, desktop, send) {
        this._wanted = maskOf(modifiers);
        // 0 while there is nobody to share with.
        this._sharing = maskOf(shareModifiers);
        this._everyDrag = everyDrag;
        this._holdMs = holdMs;
        this._slack = pointerSlack;
        this._desktop = desktop;
        this._send = send;
        this._timers = new Set();
        this._keymap = seat().get_keymap();
        this._keysChanged = this._keymap.connect('state-changed', () => this._followKeys());
        this._tracker = global.backend.get_cursor_tracker();
        this._moved = 0;
        this._hold = null;
        this._drag = null;
        this._free = pointer();
        if (everyDrag)
            this._watchSelection();
        this._followPointer();
    }

    destroy() {
        this._keymap.disconnect(this._keysChanged);
        if (this._moved)
            this._tracker.disconnect(this._moved);
        if (this._selection)
            global.display.get_selection().disconnect(this._selection);
        for (const timer of this._timers)
            GLib.source_remove(timer);
    }

    // The keys were used for something, so holding them on shows nothing.
    end() {
        this._hold = {keys: pointer().keys, spent: true};
    }

    _after(delay, run) {
        const timer = GLib.timeout_add(GLib.PRIORITY_DEFAULT, delay, () => {
            this._timers.delete(timer);
            run();
            return GLib.SOURCE_REMOVE;
        });
        this._timers.add(timer);
    }

    _followKeys() {
        const now = pointer();
        if (this._hold && this._hold.keys !== now.keys)
            this._endHold();
        if (!this._hold && now.keys === this._wanted)
            this._startHold(now);
        else if (!this._hold && this._sharing && now.keys === this._sharing)
            this._startSharing(now);
        this._followPointer();
    }

    _startHold(from) {
        const hold = {keys: from.keys, from, since: milliseconds(), announced: false};
        this._hold = hold;
        if (!this._drag) {
            this._free = from;
            // Already now: the app may select before the first movement is told here.
            this._send('drag-start');
        }
        this._after(this._holdMs, () => {
            if (this._hold !== hold || this._drag || hold.spent)
                return;
            const now = pointer();
            const lastInput = milliseconds() - global.backend.get_core_idle_monitor().get_idletime();
            // Another key means the user knows what to press, or uses another shortcut.
            const pressedMore = distance(from, now) === 0 && lastInput > hold.since + OWN_PRESS_MS;
            if (now.button || pressedMore || distance(from, now) > this._slack)
                return;
            hold.announced = true;
            this._send('hold', '', this._desktop.activeArea());
        });
    }

    // Shows at once, and nothing is dragged with these keys, so the pointer may move.
    _startSharing(now) {
        this._hold = {keys: now.keys, announced: true};
        this._send('share-hold', '', this._desktop.activeArea());
    }

    _endHold() {
        if (this._hold?.announced)
            this._send('release');
        this._hold = null;
    }

    // Listens to the pointer only while that is needed.
    _followPointer() {
        const needed = this._everyDrag || this._hold?.keys === this._wanted || this._drag !== null;
        if (needed && !this._moved) {
            this._moved = this._tracker.connect('position-invalidated', () => this._pointerMoved());
        } else if (!needed && this._moved) {
            this._tracker.disconnect(this._moved);
            this._moved = 0;
        }
    }

    _pointerMoved() {
        const now = pointer();
        if (this._hold?.announced && this._hold.from && distance(this._hold.from, now) > this._slack) {
            this._send('release');
            this._hold = {keys: this._hold.keys, spent: true};
        }
        if (this._drag)
            this._followDrag(now);
        else if (now.button)
            this._startDrag(now);
        else
            this._pointerFree(now);
    }

    _pointerFree(now) {
        this._free = now;
        // What was selected without dragging must not count for the next drag.
        const settled = milliseconds() > (this._lastDrag ?? 0) + SELECTION_SETTLE_MS;
        if (this._selected && settled) {
            this._selected = false;
            this._send('drag-start');
        }
    }

    _startDrag(now) {
        const withKeys = now.keys === this._wanted;
        // Shift is how text is selected in a program that uses the mouse itself.
        const counts = withKeys || this._everyDrag && (now.keys & ~MASKS.Shift) === 0;
        this._drag = {from: this._free, counts, withKeys, moved: false};
        this._followDrag(now);
        this._checkButton();
    }

    _followDrag(now) {
        if (!now.button) {
            this._endDrag(now);
        } else if (this._drag.counts && !this._drag.moved && distance(this._drag.from, now) >= SHORTEST_DRAG) {
            this._drag.moved = true;
            this._send('drag-move');
        }
    }

    _checkButton() {
        this._after(BUTTON_CHECK_MS, () => {
            if (!this._drag)
                return;
            this._followDrag(pointer());
            if (this._drag)
                this._checkButton();
        });
    }

    _endDrag(now) {
        const {from, counts, withKeys} = this._drag;
        this._drag = null;
        this._free = now;
        this._lastDrag = milliseconds();
        if (counts && distance(from, now) >= (withKeys ? 1 : SHORTEST_DRAG))
            this._send('drag-end', withKeys ? 'keys' : '', this._desktop.draggedArea(from, now));
        else if (counts)
            this._send('drag-cancel');
        this._followPointer();
    }

    _watchSelection() {
        this._selection = global.display.get_selection().connect('owner-changed', (_selection, type) => {
            if (type === Meta.SelectionType.SELECTION_PRIMARY)
                this._selected = true;
        });
    }
}
