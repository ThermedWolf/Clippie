import Meta from 'gi://Meta';
import Shell from 'gi://Shell';
import * as Main from 'resource:///org/gnome/shell/ui/main.js';

// Keys that belong to Clippie and no longer reach the app. GNOME refuses a key that
// something else uses already, so nothing of the user is ever replaced.
export class KeyGrabs {
    constructor(pressed) {
        this._names = new Map(); // By the action GNOME gives each key.
        this._activated = global.display.connect('accelerator-activated', (_display, action) => {
            if (this._names.has(action))
                pressed(this._names.get(action));
        });
    }

    destroy() {
        this.replace([]);
        global.display.disconnect(this._activated);
    }

    // False when the key is taken.
    add(name, accelerator, flags = Meta.KeyBindingFlags.IGNORE_AUTOREPEAT) {
        const action = global.display.grab_accelerator(accelerator, flags);
        if (action === Meta.KeyBindingAction.NONE)
            return false;
        Main.wm.allowKeybinding(Meta.external_binding_name_for_action(action), Shell.ActionMode.NORMAL);
        this._names.set(action, name);
        return true;
    }

    // Holds exactly these keys, each used on its own. Held down, an arrow key repeats.
    replace(keys) {
        for (const [action, name] of this._names) {
            if (keys.includes(name))
                continue;
            Main.wm.allowKeybinding(Meta.external_binding_name_for_action(action), Shell.ActionMode.NONE);
            global.display.ungrab_accelerator(action);
            this._names.delete(action);
        }
        const held = [...this._names.values()];
        const repeats = ['Left', 'Right', 'Up', 'Down'];
        for (const key of keys.filter(name => !held.includes(name)))
            this.add(key, key, repeats.includes(key) ? Meta.KeyBindingFlags.NONE : Meta.KeyBindingFlags.IGNORE_AUTOREPEAT);
    }
}
