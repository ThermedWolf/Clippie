// What Clippie cannot do itself on GNOME: global shortcuts, following the held keys and
// drags, and putting text into other apps. Clippie draws everything itself.
//
// Any program can call this over D-Bus, and it could read along or type with it. So it
// only answers the Clippie that was installed together with it, and tells only that one.
import Gio from 'gi://Gio';
import GLib from 'gi://GLib';
import {Extension} from 'resource:///org/gnome/shell/extensions/extension.js';

import {Desktop} from './desktop.js';
import {HeldKeys} from './held-keys.js';
import {KeyGrabs} from './key-grabs.js';
import {Paster} from './paster.js';

// Raise this together with the one in gnome_shell.cpp when the interface changes. After an
// update, GNOME keeps running the old extension until the user logs in again.
const PROTOCOL = 3;
const NAME = 'io.github.thermedwolf.Clippie.Shell';
// The only keys that the bar, the history and the share screen take. The last ones are 1 to 9,
// by their place on the keyboard.
const CATCHABLE = ['Left', 'Right', 'Up', 'Down', 'Return', 'KP_Enter', 'Escape',
    '0x0a', '0x0b', '0x0c', '0x0d', '0x0e', '0x0f', '0x10', '0x11', '0x12'];
const PATH = '/io/github/thermedwolf/Clippie/Shell';
const INTERFACE = `<node><interface name="${NAME}">
  <method name="Start">
    <arg name="protocol" type="u" direction="in"/>
    <arg name="options" type="a{sv}" direction="in"/>
    <arg name="taken" type="as" direction="out"/>
  </method>
  <method name="CatchKeys"><arg name="keys" type="as" direction="in"/></method>
  <method name="ActiveWindow">
    <arg name="app" type="s" direction="out"/>
    <arg name="takesText" type="b" direction="out"/>
  </method>
  <method name="Type">
    <arg name="text" type="s" direction="in"/>
    <arg name="delay" type="u" direction="in"/>
  </method>
  <method name="Paste"><arg name="terminal" type="b" direction="in"/></method>
  <method name="Copy"/>
  <signal name="Event">
    <arg name="name" type="s"/>
    <arg name="detail" type="s"/>
    <arg name="monitor" type="s"/>
    <arg name="area" type="ai"/>
  </signal>
</interface></node>`;

// The program that belongs to this copy: both are below /usr, or both below ~/.local.
function clippieBeside(extensionPath) {
    return GLib.build_filenamev([extensionPath, '../../../..', 'bin/clippie']);
}

// The same for every path to one file.
function fileId(path) {
    return Gio.File.new_for_path(path).query_info('id::file', Gio.FileQueryInfoFlags.NONE, null)
        .get_attribute_string('id::file');
}

export default class ClippieExtension extends Extension {
    enable() {
        this._exported = Gio.DBusExportedObject.wrapJSObject(INTERFACE, this);
        this._exported.export(Gio.DBus.session, PATH);
        this._name = Gio.bus_own_name_on_connection(Gio.DBus.session, NAME, Gio.BusNameOwnerFlags.NONE, null, null);
    }

    // Also when the screen locks, so nothing of this works there.
    disable() {
        this._stop();
        Gio.bus_unown_name(this._name);
        this._exported.unexport();
        this._exported = null;
    }

    _stop() {
        if (this._clientWatch)
            Gio.bus_unwatch_name(this._clientWatch);
        this._clientWatch = 0;
        this._client = null;
        for (const part of [this._heldKeys, this._shortcuts, this._caught, this._paster, this._desktop])
            part?.destroy();
        this._heldKeys = this._shortcuts = this._caught = this._paster = this._desktop = null;
    }

    async _isClippie(sender) {
        const reply = await new Promise((resolve, reject) => {
            Gio.DBus.session.call('org.freedesktop.DBus', '/org/freedesktop/DBus', 'org.freedesktop.DBus',
                'GetConnectionUnixProcessID', new GLib.Variant('(s)', [sender]), null, Gio.DBusCallFlags.NONE, -1, null,
                (bus, result) => {
                    try {
                        resolve(bus.call_finish(result));
                    } catch (error) {
                        reject(error);
                    }
                });
        });
        const [process] = reply.deepUnpack();
        return fileId(`/proc/${process}/exe`) === fileId(clippieBeside(this.path));
    }

    // Runs `method` for the running Clippie, and refuses anyone else.
    async _answer(invocation, method) {
        try {
            if (invocation.get_sender() !== this._client)
                throw new Error('Only Clippie may use this');
            invocation.return_value(await method());
        } catch (error) {
            invocation.return_dbus_error(`${NAME}.Error`, error.message);
        }
    }

    async StartAsync([protocol, options], invocation) {
        const sender = invocation.get_sender();
        try {
            if (!await this._isClippie(sender))
                throw new Error('Only Clippie may use this');
            if (!this._exported) // Turned off meanwhile.
                throw new Error('Turned off');
        } catch (error) {
            invocation.return_dbus_error(`${NAME}.Error`, error.message);
            return;
        }
        if (protocol !== PROTOCOL) {
            invocation.return_dbus_error(`${NAME}.OtherVersion`, `This speaks version ${PROTOCOL}`);
            return;
        }
        invocation.return_value(new GLib.Variant('(as)', [this._start(sender, options)]));
    }

    // Gives the keys that something else uses already.
    _start(client, options) {
        this._stop();
        this._client = client;
        this._clientWatch = Gio.bus_watch_name_on_connection(Gio.DBus.session, client, Gio.BusNameWatcherFlags.NONE,
            null, () => this._stop());

        const {modifiers, shortcuts, shareModifiers, shareShortcuts, everyDrag, holdMs, pointerSlack} =
            Object.fromEntries(Object.entries(options).map(([name, value]) => [name, value.deepUnpack()]));
        const send = (name, detail = '', place = null) => this._send(name, detail, place);
        this._desktop = new Desktop(send);
        this._paster = new Paster();
        this._caught = new KeyGrabs(key => send('key', key));
        this._heldKeys = new HeldKeys({modifiers, shareModifiers, everyDrag, holdMs, pointerSlack}, this._desktop, send);
        this._shortcuts = new KeyGrabs(name => {
            this._heldKeys.end();
            send('shortcut', name, this._desktop.activeArea());
        });
        const takenWith = (held, keys) => {
            const prefix = held.map(name => `<${name}>`).join('');
            return Object.entries(keys)
                .filter(([name, key]) => !this._shortcuts.add(name, prefix + key))
                .map(([name]) => name);
        };
        return [...takenWith(modifiers, shortcuts), ...takenWith(shareModifiers, shareShortcuts)];
    }

    _send(name, detail, place) {
        Gio.DBus.session.emit_signal(this._client, PATH, NAME, 'Event',
            new GLib.Variant('(sssai)', [name, detail, place?.monitor ?? '', place?.area ?? []]));
    }

    CatchKeysAsync([keys], invocation) {
        this._answer(invocation, () => {
            this._caught.replace(keys.filter(key => CATCHABLE.includes(key)));
            this._desktop.watchFocus(keys.includes('Escape'));
            return null;
        });
    }

    ActiveWindowAsync(_, invocation) {
        this._answer(invocation, () => new GLib.Variant('(sb)', [this._desktop.activeApp(), this._paster.canType()]));
    }

    TypeAsync([text, delay], invocation) {
        this._answer(invocation, async () => {
            await this._paster.type(text, delay);
            return null;
        });
    }

    PasteAsync([terminal], invocation) {
        this._answer(invocation, async () => {
            await this._paster.paste(terminal);
            return null;
        });
    }

    CopyAsync(_, invocation) {
        this._answer(invocation, async () => {
            await this._paster.copy();
            return null;
        });
    }
}
