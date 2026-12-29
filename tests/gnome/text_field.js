// A window with a text field, for gnome_tests.py. It writes what is in the field to a file,
// and makes a second one once it has the keyboard.
imports.gi.versions.Gtk = '4.0';
const {GLib, Gtk} = imports.gi;

Gtk.init();
const loop = new GLib.MainLoop(null, false);
const field = new Gtk.TextView({monospace: true});
field.buffer.connect('changed', () => GLib.file_set_contents(ARGV[0], field.buffer.text));
field.buffer.text = ARGV[1] ?? '';
const window = new Gtk.Window({title: 'Clippie test field', default_width: 700, default_height: 400, child: field});
window.connect('close-request', () => loop.quit());
field.connect('notify::has-focus', () => window.is_active && GLib.file_set_contents(`${ARGV[0]}.ready`, ''));
window.connect('notify::is-active', () => field.has_focus && GLib.file_set_contents(`${ARGV[0]}.ready`, ''));
window.present();
loop.run();
