// A window with a text field, for gnome_tests.py. It writes what is in the field to a file,
// and makes a second one once it has the keyboard. With a third argument, the address of a
// file, it copies that file at that moment.
imports.gi.versions.Gtk = '4.0';
const {Gdk, GLib, Gtk} = imports.gi;

Gtk.init();
const loop = new GLib.MainLoop(null, false);
const field = new Gtk.TextView({monospace: true});
field.buffer.connect('changed', () => GLib.file_set_contents(ARGV[0], field.buffer.text));
field.buffer.text = ARGV[1] ?? '';
const window = new Gtk.Window({title: 'Clippie test field', default_width: 700, default_height: 400, child: field});
window.connect('close-request', () => loop.quit());
function ready() {
    if (!field.has_focus || !window.is_active)
        return;
    GLib.file_set_contents(`${ARGV[0]}.ready`, '');
    if (ARGV[2])
        window.get_clipboard().set_content(Gdk.ContentProvider.new_for_bytes('text/uri-list', new GLib.Bytes(`${ARGV[2]}\r\n`)));
}
field.connect('notify::has-focus', ready);
window.connect('notify::is-active', ready);
window.present();
loop.run();
