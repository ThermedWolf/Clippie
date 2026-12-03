#!/usr/bin/env python3
"""uinput mouse injector for Clippie verification: real pointer motion events.

Creates a virtual mouse via /dev/uinput and moves the pointer in small
relative steps from A to B, exactly like a real mouse (same mechanism as
ydotool). Compositor cursor warps teleport the pointer without reliable
enter/leave delivery, so hover verification (strip ↔ bar) needs real motion.

Requirement: /dev/uinput must be writable by the seat user (ACL or udev rule);
on a default Arch install it is root-only, so grant access once with
`sudo setfacl -m u:$USER /dev/uinput`.

Usage:
    python3 tools/umouse.py <x0> <y0> <x1> <y1> [steps]

Coordinates are logical px (the same space `hyprctl cursorpos` reports).
The script first teleports the compositor cursor to (x0, y0) via
`hyprctl eval` (a warp is fine for the start point — no enter event is
needed mid-air), then emits `steps` relative deltas to (x1, y1) so GTK
sees continuous movement and fires enter/leave, not a teleport.
"""
import fcntl
import os
import struct
import subprocess
import sys
import time

UI_SET_EVBIT = 0x40045564
UI_SET_KEYBIT = 0x40045565
UI_SET_RELBIT = 0x40045566
UI_DEV_SETUP = 0x405C5503
UI_DEV_CREATE = 0x5501
UI_DEV_DESTROY = 0x5502

EV_SYN = 0
EV_KEY = 1
EV_REL = 2
REL_X = 0
REL_Y = 1

# A button-less relative device is not classified as a mouse by libinput
# (verified: Hyprland ignores it entirely); a 3-button mouse is unambiguous.
BTN_LEFT = 0x110
BTN_RIGHT = 0x111
BTN_MIDDLE = 0x112


def event(fd, etype, code, value):
    os.write(fd, struct.pack("<qqHHi", 0, 0, etype, code, value))


def warp(x: int, y: int):
    """Teleport the compositor cursor; the script then walks from there."""
    lua = f'hl.dispatch(hl.dsp.cursor.move({{ x = {x}, y = {y} }}))'
    subprocess.run(["hyprctl", "eval", lua], capture_output=True, check=True)


def main():
    if len(sys.argv) not in (5, 6):
        sys.exit(f"usage: {sys.argv[0]} <x0> <y0> <x1> <y1> [steps]")
    x0, y0, x1, y1 = (int(v) for v in sys.argv[1:5])
    steps = int(sys.argv[5]) if len(sys.argv) == 6 else 40

    fd = os.open("/dev/uinput", os.O_WRONLY)
    try:
        fcntl.ioctl(fd, UI_SET_EVBIT, EV_KEY)
        fcntl.ioctl(fd, UI_SET_EVBIT, EV_REL)
        fcntl.ioctl(fd, UI_SET_EVBIT, EV_SYN)
        fcntl.ioctl(fd, UI_SET_RELBIT, REL_X)
        fcntl.ioctl(fd, UI_SET_RELBIT, REL_Y)
        for button in (BTN_LEFT, BTN_RIGHT, BTN_MIDDLE):
            fcntl.ioctl(fd, UI_SET_KEYBIT, button)

        # struct uinput_setup: input_id(8) + name[80] + ff_effects_max(4)
        name = b"clippie-umouse".ljust(80, b"\0")
        setup = struct.pack("<HHHH", 3, 1, 2, 1) + name + struct.pack("<I", 0)
        fcntl.ioctl(fd, UI_DEV_SETUP, setup)
        fcntl.ioctl(fd, UI_DEV_CREATE)
        time.sleep(0.3)  # let libinput/Hyprland pick up the new mouse

        # Warp AFTER the device exists: warping first and then adding a
        # device made the compositor drop the following motion events.
        warp(x0, y0)
        time.sleep(0.5)

        # Walk from (x0, y0) to (x1, y1) in small relative steps; the last
        # step absorbs rounding so the pointer lands exactly on target.
        cx, cy = x0, y0
        for step in range(steps):
            last = step == steps - 1
            dx = (x1 - cx) if last else round((x1 - x0) / steps)
            dy = (y1 - cy) if last else round((y1 - y0) / steps)
            if dx:
                event(fd, EV_REL, REL_X, dx)
            if dy:
                event(fd, EV_REL, REL_Y, dy)
            event(fd, EV_SYN, 0, 0)
            cx, cy = cx + dx, cy + dy
            time.sleep(0.004)
        time.sleep(0.1)

        fcntl.ioctl(fd, UI_DEV_DESTROY)
    finally:
        os.close(fd)
    print(f"moved: ({x0},{y0}) -> ({x1},{y1}) in {steps} steps")


if __name__ == "__main__":
    main()
