#!/usr/bin/python3
"""Uses the installed Clippie as somebody on Ubuntu would: with real keys and a real pointer,
in a GNOME session without a screen. bin/ubuntu starts it; it needs GNOME's unsafe mode."""

import json
import os
import shutil
import sqlite3
import subprocess
import sys
import tempfile
import time
import traceback
from pathlib import Path

from gi.repository import Gio, GLib

from window_mask import WindowMask

HERE = Path(__file__).parent
CTRL, ALT, SHIFT, SUPER = 29, 56, 42, 125  # As Linux numbers the keys.
A, C, V, B, SPACE, ESC, ENTER, LEFT, RIGHT, DOWN = 30, 46, 47, 48, 57, 1, 28, 105, 106, 108
ONE, F4 = 2, 62
HOLD_SECONDS = 0.25
EXTENSION = "io.github.thermedwolf.Clippie.Shell"

bus = Gio.bus_get_sync(Gio.BusType.SESSION)


def has_started():
    try:
        return shell("Main.layoutManager._startingUp === false")
    except GLib.Error:  # It does not answer yet.
        return False


def call(name, path, interface, method, arguments=None):
    return bus.call_sync(name, path, interface, method, arguments, None, Gio.DBusCallFlags.NONE, 15000).unpack()


def shell(code):
    """Runs JavaScript inside GNOME Shell and gives its value."""
    done, value = call("org.gnome.Shell", "/org/gnome/Shell", "org.gnome.Shell", "Eval", GLib.Variant("(s)", (code,)))
    if not done:
        raise RuntimeError(value)
    return json.loads(value) if value else None


def until(what, condition, seconds=5):
    end = time.monotonic() + seconds
    while True:
        value = condition()
        if value:
            return value
        if time.monotonic() > end:
            raise AssertionError(f"This did not happen: {what}")
        time.sleep(0.05)


class ScreenScale:
    """Changes the scale of the screen. X apps have to hear of it before they start."""

    def __init__(self):
        self.publisher = subprocess.Popen(
            ["python3", HERE / "publish_scale.py", "96"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True
        )
        self.publisher.stdout.readline()

    def set(self, percent):
        subprocess.run(
            ["gdctl", "set", "--logical-monitor", "--primary", "--scale", str(percent / 100), "--monitor", "Meta-0"],
            check=True, stdout=subprocess.DEVNULL,
        )
        # X apps draw at 200% for 150% as well, and GNOME makes that smaller.
        print(96 if percent == 100 else 192, file=self.publisher.stdin, flush=True)
        self.publisher.stdout.readline()


class Input:
    """Keys and a pointer that GNOME cannot tell from real ones."""

    NAME = "org.gnome.Mutter.RemoteDesktop"

    def __init__(self):
        (self.path,) = call(self.NAME, "/org/gnome/Mutter/RemoteDesktop", self.NAME, "CreateSession")
        self._send("Start")
        # Away from the bar and from GNOME's notifications, which take the keyboard under the
        # pointer. The corner it starts in, which opens the overview, stops the first move.
        self.move_to(900, 700)
        self.move_to(900, 700)
        self.tap(SHIFT)

    def _send(self, method, arguments=None, pause=0.02):
        call(self.NAME, self.path, self.NAME + ".Session", method, arguments)
        time.sleep(pause)

    def down(self, *keys):
        for key in keys:
            self._send("NotifyKeyboardKeycode", GLib.Variant("(ub)", (key, True)))

    def up(self, *keys):
        for key in keys:
            self._send("NotifyKeyboardKeycode", GLib.Variant("(ub)", (key, False)))

    def tap(self, *keys):
        self.down(*keys)
        self.up(*reversed(keys))

    def tap_at_once(self, key):
        for down in (True, False):
            self._send("NotifyKeyboardKeycode", GLib.Variant("(ub)", (key, down)), pause=0)

    def move_by(self, x, y):
        self._send("NotifyPointerMotionRelative", GLib.Variant("(dd)", (x, y)))

    def move_to(self, x, y):
        # GNOME moves the pointer too, when the scale changes.
        now_x, now_y, _ = shell("global.get_pointer()")
        self.move_by(x - now_x, y - now_y)

    def button(self, pressed):
        self._send("NotifyPointerButton", GLib.Variant("(ib)", (272, pressed)))


class Clippie:
    def __init__(self, setting="", friend=""):
        self.home = Path(tempfile.mkdtemp(prefix="clippie-test-"))
        config = self.home / "config/clippie"
        config.mkdir(parents=True)
        # Nothing but the shortcuts may answer here.
        (config / "settings.ini").write_text("[General]\ndiscoverable=false\nfirewallAnswered=true\n" + setting)
        if friend:  # One whose device is away.
            data = self.home / "data/clippie"
            data.mkdir(parents=True)
            (data / "devices.ini").write_text(f"[friend-{'ab' * 32}]\nname={friend}\nkind=laptop\n")
        self.log = open(self.home / "log", "w+")
        self.environment = os.environ | {"XDG_DATA_HOME": str(self.home / "data"), "XDG_CONFIG_HOME": str(self.home / "config")}
        self.process = subprocess.Popen(["/usr/bin/clippie"], env=self.environment, stdout=self.log, stderr=self.log)

    def windows(self):
        return shell("""global.get_window_actors().map(a => a.meta_window).filter(w => w.get_pid() === %d).map(w => {
            const r = w.get_frame_rect(); return {title: w.title, x: r.x, y: r.y, width: r.width, height: r.height,
                                                  free: w.is_override_redirect()}; })""" % self.process.pid)

    def shows(self, title):
        return next((window for window in self.windows() if window["title"] == title), None)

    def history_is_open(self):
        # The window that closes it on a click elsewhere exists only then.
        return any(not window["title"] or window["title"] not in ("Clippie", "Clippie keys") for window in self.windows())

    def copies(self):
        database = sqlite3.connect(f"file:{self.home}/data/clippie/history.db?mode=ro", uri=True)
        table = database.execute("select name from sqlite_master where type='table' and name not like 'sqlite%'").fetchone()[0]
        return [text for row in database.execute(f"select * from {table}") for text in row if isinstance(text, str)]

    def quit(self):
        subprocess.run(["/usr/bin/clippie", "--quit"], env=self.environment, check=True, timeout=10)
        self.process.wait(10)


class Field:
    """A text field in a window of its own, which has the keyboard."""

    def __init__(self, text="", under_x11=False, copied_file=""):
        self.file = Path(tempfile.mkstemp(prefix="field-")[1])
        environment = os.environ | ({"GDK_BACKEND": "x11"} if under_x11 else {})
        self.process = subprocess.Popen(["gjs", HERE / "text_field.js", self.file, text, copied_file], env=environment,
                                        stderr=subprocess.DEVNULL)
        until("the field opens", lambda: focus("Clippie test field"), 15)
        # The app itself may hear of that later, and would miss a paste before it does.
        until("the field has the keyboard", Path(f"{self.file}.ready").exists, 15)
        time.sleep(0.4)

    def text(self):
        return self.file.read_text()

    def reads(self, wanted, seconds=5):
        try:
            until("", lambda: self.text() == wanted, seconds)
        except AssertionError:
            raise AssertionError(f"The field has {self.text()!r} and not {wanted!r}") from None

    def close(self):
        self.process.kill()
        self.process.wait()


def focus(title):
    return shell("""(() => { Main.overview.hide();
        const w = global.get_window_actors().map(a => a.meta_window).find(w => w.title === %s);
        if (!w) return false;
        w.activate(global.get_current_time()); w.move_frame(true, 200, 200);
        return global.display.focus_window === w; })()""" % json.dumps(title))


def window_place():
    return shell("(() => { const r = global.display.focus_window.get_frame_rect(); return [r.x, r.y, r.width, r.height]; })()")


def copy(keys, text):
    """Copies `text` in an app, the ordinary way."""
    field = Field(text)
    keys.tap(CTRL, A)
    keys.tap(CTRL, C)
    until(f"{text!r} is saved", lambda: text in clippie.copies())
    field.close()


def the_bar_rests_below_the_panel():
    until("the bar shows", lambda: clippie.shows("Clippie"), 10)
    panel = shell("Main.panel.height")
    # The extension tells where the panel ends just after the bar shows.
    until("the bar is below the panel", lambda: clippie.shows("Clippie")["y"] == panel)
    bar = clippie.shows("Clippie")
    assert bar["free"], bar
    assert abs(bar["x"] + bar["width"] / 2 - shell("global.stage.width") / 2) <= 40, bar


def bar_reacts_to_the_pointer():
    bar = clippie.shows("Clippie")
    middle = bar["x"] + bar["width"] // 2
    keys.move_to(middle, bar["y"] + 200)
    keys.move_to(middle, bar["y"] + 2)
    time.sleep(0.5)
    keys.tap(DOWN)  # Opens the history from the hovered bar.
    until("the arrow opens the history", clippie.history_is_open)
    keys.tap(ESC)
    keys.move_to(middle, bar["y"] + 300)
    until("Esc closes it", lambda: not clippie.history_is_open())
    time.sleep(0.5)


def the_bar_works_on_a_scaled_screen():
    width = clippie.shows("Clippie")["width"]

    def is_in_place():
        bar = clippie.shows("Clippie")
        off_center = bar["x"] + bar["width"] / 2 - shell("global.stage.width") / 2
        return bar["width"] == width and bar["y"] == shell("Main.panel.height") and abs(off_center) <= 40

    try:
        for percent in (200, 150, 100, 150, 100):
            screen_scale.set(percent)
            time.sleep(0.7)  # What was right may still move.
            until(f"the bar is in place at {percent}%: {clippie.shows('Clippie')}", is_in_place)
            bar_reacts_to_the_pointer()
    finally:
        screen_scale.set(100)


def copies_are_saved():
    copy(keys, "long " * 20000)  # It comes in several parts.
    copy(keys, "older copy")
    copy(keys, "two\nlines")
    copy(keys, "newest é€")


def types_while_the_keys_are_held():
    field = Field()
    keys.down(CTRL, ALT)
    keys.tap(ONE)
    field.reads("newest é€")
    keys.tap(ONE + 2)
    field.reads("newest é€older copy")
    keys.up(ALT, CTRL)
    field.close()


def pastes_lines_once_the_keys_are_up():
    field = Field()
    keys.down(CTRL, ALT)
    keys.tap(ONE + 1)
    time.sleep(0.3)
    keys.up(ALT, CTRL)
    field.reads("two\nlines")
    field.close()


def pastes_into_an_app_on_xwayland():
    field = Field(under_x11=True)
    keys.down(CTRL, ALT)
    keys.tap(ONE)
    keys.up(ALT, CTRL)
    field.reads("newest é€")
    field.close()


def pastes_into_a_terminal_without_running_it():
    output = Path(tempfile.mktemp(prefix="terminal-"))
    terminal = subprocess.Popen(["gnome-terminal", "--wait", "--title=Clippie test terminal", "--", "sh", "-c", f"cat > {output}"],
                                stderr=subprocess.DEVNULL)
    until("the terminal opens", lambda: focus("Clippie test terminal"), 15)
    time.sleep(0.6)
    keys.down(CTRL, ALT)
    keys.tap(ONE)
    keys.up(ALT, CTRL)
    time.sleep(0.8)
    assert output.read_text() == "", "It pressed Enter"
    keys.tap(ENTER)
    until("the terminal gets the text", lambda: output.read_text() == "newest é€\n")
    keys.tap(CTRL, C)
    terminal.wait(5)


def files_are_saved_and_pasted():
    file = clippie.home / "a file.txt"
    file.write_text("12345")
    field = Field(copied_file=file.as_uri())
    until("the file is saved with its size", lambda: f"5\n{file.as_uri()}" in clippie.copies())
    field.close()
    field = Field()
    keys.down(CTRL, ALT)
    keys.tap(ONE)
    keys.up(ALT, CTRL)
    field.reads(str(file))  # A field for text gets where it is.
    file.unlink()
    keys.down(CTRL, ALT)
    keys.tap(ONE)
    keys.up(ALT, CTRL)
    time.sleep(1)
    field.reads(str(file))  # It is gone, so nothing came after it.
    field.close()


def holding_the_keys_shows_the_hints():
    field = Field()
    keys.down(CTRL, ALT)
    until("the hints show", lambda: clippie.shows("Clippie keys"), 2)
    time.sleep(0.2)
    assert not shell("global.display.get_monitor_in_fullscreen(0)"), "GNOME takes them for a fullscreen app"
    keys.up(ALT, CTRL)
    until("the hints close", lambda: not clippie.shows("Clippie keys"), 2)
    # Another shortcut, or a moving pointer, means the user knows what to do.
    for tap in (keys.tap, keys.tap_at_once):
        keys.down(CTRL, ALT)
        tap(B)
        time.sleep(HOLD_SECONDS + 0.15)
        assert not clippie.shows("Clippie keys"), "They show after another key"
        keys.up(ALT, CTRL)
    keys.down(CTRL, ALT)
    keys.move_to(600, 500)
    time.sleep(HOLD_SECONDS + 0.15)
    assert not clippie.shows("Clippie keys"), "They show while the pointer moves"
    keys.up(ALT, CTRL)
    field.close()


def the_history_closes_with_its_animation():
    mask = WindowMask("Clippie")
    resting = mask.height()
    keys.tap(CTRL, ALT, V)
    until("the history opens", clippie.history_is_open)
    time.sleep(0.5)
    assert mask.height() > resting, "The open history is cut off"
    started = time.monotonic()
    keys.tap(ESC)
    # What the mask leaves out is not drawn, so it may only shrink after the 220 ms of the panel.
    while mask.height() > resting:
        assert time.monotonic() - started < 5, "The mask never shrinks"
        time.sleep(0.005)
    took = time.monotonic() - started
    assert took >= 0.22, f"The history is gone after {took:.2f} s"


def the_history_takes_the_keys_it_needs():
    field = Field()
    keys.tap(CTRL, ALT, V)
    until("the history opens", clippie.history_is_open)
    keys.tap(RIGHT)
    keys.tap(RIGHT)
    keys.tap(LEFT)
    keys.tap(ENTER)
    until("the history closes", lambda: not clippie.history_is_open())
    field.reads("two\nlines")
    keys.tap(CTRL, ALT, V)
    until("the history opens again", clippie.history_is_open)
    keys.tap(ESC)
    until("Esc closes it", lambda: not clippie.history_is_open())
    keys.tap(ENTER)  # The app has its keys back.
    field.reads("two\nlines\n")
    keys.tap(CTRL, ALT, SPACE)
    until("the bar opens", clippie.history_is_open)
    keys.tap(CTRL, ALT, SPACE)
    until("the bar closes", lambda: not clippie.history_is_open())
    field.close()


def dragging_with_the_keys_copies():
    # GTK 4.24 loses every second change of the selection, so an even and an odd number.
    for steps, words in ((10, "dragged words"), (9, "other words")):
        field = Field(f"{words}\n" * 8)
        drag_over_the_field(CTRL, ALT, steps=steps)
        until(f"{words!r} is saved", lambda: any(text.strip() == words for text in clippie.copies()))
        field.close()


def the_bar_opens_under_the_pointer_and_hides_for_fullscreen():
    field = Field()
    bar_reacts_to_the_pointer()
    bar = clippie.shows("Clippie")
    middle = bar["x"] + bar["width"] // 2
    shell("global.display.focus_window.make_fullscreen()")
    time.sleep(0.8)
    keys.move_to(middle, bar["y"] + 2)
    time.sleep(0.5)
    keys.tap(DOWN)
    time.sleep(0.3)
    assert not clippie.history_is_open(), "The bar is over a fullscreen app"
    keys.move_to(middle, bar["y"] + 300)
    field.close()


def a_click_closes_the_history_over_a_fullscreen_app():
    field = Field("text")
    shell("global.display.focus_window.make_fullscreen()")
    time.sleep(0.8)
    keys.tap(CTRL, ALT, V)
    until("the history opens", clippie.history_is_open)
    time.sleep(0.5)
    keys.move_to(700, 800)
    keys.button(True)
    keys.button(False)
    until("the click closes it", lambda: not clippie.history_is_open())
    keys.tap(CTRL, A)
    keys.tap(ENTER)  # Goes to the app, and pastes nothing.
    field.reads("\n")
    field.close()


def others_cannot_use_the_extension():
    for method, arguments in (("Start", GLib.Variant("(ua{sv})", (3, {}))), ("Paste", GLib.Variant("(b)", (False,))),
                              ("Type", GLib.Variant("(su)", ("x", 0))), ("CatchKeys", GLib.Variant("(as)", (["a"],)))):
        try:
            call(EXTENSION, "/" + EXTENSION.replace(".", "/"), EXTENSION, method, arguments)
        except GLib.Error as error:
            assert "Only Clippie may use this" in error.message, error.message
        else:
            raise AssertionError(f"Anyone can call {method}")


def drag_over_the_field(*held, steps=10):
    x, y, width, _ = window_place()
    keys.move_to(x + 4, y + 90)
    keys.down(*held)
    keys.button(True)
    for step in range(1, steps + 1):
        keys.move_to(x + 4 + step * (width - 40) // steps, y + 90)
    keys.button(False)
    keys.up(*reversed(held))


def an_ordinary_drag_copies_only_when_asked():
    global clippie
    field = Field("plain drag\n" * 8)
    copied = lambda: any(text.strip() == "plain drag" for text in clippie.copies())
    drag_over_the_field()
    time.sleep(0.8)
    assert not copied(), "It copied without being asked"
    field.close()
    clippie.quit()
    clippie = Clippie("copyEveryDrag=true")
    until("the bar shows", lambda: clippie.shows("Clippie"), 10)
    time.sleep(0.5)
    field = Field("plain drag\n" * 8)
    keys.move_to(100, 900)
    drag_over_the_field()
    until("the dragged text is saved", copied)
    field.close()


def sharing_takes_the_numbers_and_gives_them_back():
    global clippie
    field = Field()
    keys.tap(CTRL, ALT, SHIFT, ONE)
    time.sleep(0.5)
    assert not clippie.history_is_open(), "It shares without anybody to share with"
    field.close()
    clippie.quit()
    clippie = Clippie(friend="Sam")
    until("the bar shows", lambda: clippie.shows("Clippie"), 10)
    time.sleep(0.5)
    copy(keys, "for Sam")
    field = Field()
    keys.tap(CTRL, ALT, SHIFT, ONE)
    until("the share screen opens", clippie.history_is_open)
    time.sleep(0.3)
    keys.tap(ONE + 1)  # There is no second device.
    time.sleep(0.3)
    assert clippie.history_is_open(), "The wrong number closed it"
    keys.tap(ONE)
    until("the app has the keys back", lambda: not clippie.history_is_open())
    keys.tap(ONE)
    field.reads("1")
    # Without letting go of the keys in between.
    keys.down(CTRL, ALT, SHIFT)
    until("the copies to share show", lambda: clippie.shows("Clippie keys"), 2)
    keys.move_to(640, 480)
    time.sleep(HOLD_SECONDS)
    assert clippie.shows("Clippie keys"), "They go away when the pointer moves"
    keys.tap(ONE)
    until("the share screen opens again", clippie.history_is_open)
    until("the copies to share are gone", lambda: not clippie.shows("Clippie keys"))
    keys.tap(ONE)
    until("the second number sends it", lambda: not clippie.history_is_open())
    keys.up(SHIFT, ALT, CTRL)
    field.reads("1")
    keys.down(CTRL, ALT, SHIFT)
    until("they show again", lambda: clippie.shows("Clippie keys"), 2)
    keys.up(SHIFT, ALT, CTRL)
    until("they close with the keys", lambda: not clippie.shows("Clippie keys"), 2)
    field.close()


def works_again_after_the_screen_was_locked():
    # GNOME turns extensions off and on around the lock screen.
    for method in ("disableExtension", "enableExtension"):
        shell(f"Main.extensionManager.{method}('clippie@thermedwolf.github.io')")
        time.sleep(0.6)
    copy(keys, "after the lock")
    field = Field()
    keys.tap(CTRL, ALT, ONE)
    field.reads("after the lock")
    field.close()


def extension(change=""):
    return shell("(() => { const manager = Main.extensionManager, id = 'clippie@thermedwolf.github.io', found = manager.lookup(id);"
                 " %s; return {state: found.state, enabled: global.settings.get_strv('enabled-extensions').includes(id)}; })()" % change)


def says_why_the_extension_does_not_run():
    global clippie
    turned_on = "gnomeExtensionTurnedOn=true"
    until("the first start is remembered", lambda: turned_on in (clippie.home / "config/clippie/settings.ini").read_text())
    clippie.quit()
    extension("manager.disableExtension(id)")
    time.sleep(0.6)
    try:
        for setting, change, reason in ((turned_on, "", "the user turned it off"),
                                        ("", "found.state = 4", "this version of GNOME is not supported")):
            extension(change)
            clippie = Clippie(setting + "\n")
            until(f"it says that {reason}", lambda: reason in (clippie.home / "log").read_text(), 10)
            time.sleep(0.5)
            assert not extension()["enabled"], "Clippie turned it on"
            clippie.quit()
    finally:
        extension("found.state = 2")
    # Turned on again by the user while Clippie runs.
    clippie = Clippie(turned_on + "\n")
    until("the bar shows", lambda: clippie.shows("Clippie"), 10)
    extension("manager.enableExtension(id)")
    time.sleep(0.6)
    copy(keys, "turned on again")
    field = Field()
    keys.tap(CTRL, ALT, ONE)
    field.reads("turned on again")
    field.close()


def the_settings_open_in_front():
    subprocess.run(["/usr/bin/clippie", "--settings"], env=clippie.environment, check=True, timeout=10)
    until("the settings have the keyboard", lambda: shell("global.display.focus_window?.get_pid()") == clippie.process.pid)
    keys.tap(ALT, F4)
    until("they close", lambda: shell("global.display.focus_window?.get_pid() ?? 0") != clippie.process.pid)


def quitting_gives_the_keys_back():
    clippie.quit()
    free = shell("""(() => { const id = global.display.grab_accelerator('<Control><Alt>v', 0);
        if (id) global.display.ungrab_accelerator(id); return id !== 0; })()""")
    assert free, "Ctrl+Alt+V is still taken"


TESTS = [the_bar_rests_below_the_panel, copies_are_saved, types_while_the_keys_are_held, pastes_lines_once_the_keys_are_up,
         the_bar_works_on_a_scaled_screen,
         pastes_into_an_app_on_xwayland, pastes_into_a_terminal_without_running_it, holding_the_keys_shows_the_hints,
         the_history_closes_with_its_animation, the_history_takes_the_keys_it_needs, the_bar_opens_under_the_pointer_and_hides_for_fullscreen,
         a_click_closes_the_history_over_a_fullscreen_app, files_are_saved_and_pasted, dragging_with_the_keys_copies, others_cannot_use_the_extension, the_settings_open_in_front,
         works_again_after_the_screen_was_locked, says_why_the_extension_does_not_run, sharing_takes_the_numbers_and_gives_them_back,
         an_ordinary_drag_copies_only_when_asked, quitting_gives_the_keys_back]

if __name__ == "__main__":
    until("GNOME starts", has_started, 30)
    keys = Input()
    screen_scale = ScreenScale()
    clippie = Clippie()
    failed = 0
    for test in TESTS:
        started = time.monotonic()
        try:
            test()
            print(f"PASS  {test.__name__} ({time.monotonic() - started:.1f} s)", flush=True)
        except Exception:
            failed += 1
            print(f"FAIL  {test.__name__}\n{traceback.format_exc(limit=3)}", flush=True)
            keys.up(ONE, ONE + 1, ONE + 2, ALT, CTRL)
            keys.button(False)
            subprocess.run(["pkill", "-f", "text_field.js"], check=False)
            if clippie.process.poll() is not None:
                break  # Nothing else can work either.
    screen_scale.publisher.kill()
    clippie.process.kill()
    clippie.log.seek(0)
    print("Clippie said:", clippie.log.read())
    shutil.rmtree(clippie.home)
    sys.exit(1 if failed else 0)
