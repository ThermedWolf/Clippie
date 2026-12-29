"""Tells X apps the scale of the screen, as gsd-xsettings does in a real session.

That one hangs in a container, where gvfs cannot start. This takes the dots per inch as
argument, then a new one on each line of its input, and answers each with a line.
"""

import ctypes
import struct
import sys

x11 = ctypes.CDLL("libX11.so.6")
POINTER, ID, INT = ctypes.c_void_p, ctypes.c_ulong, ctypes.c_int
STRING, RESOURCE_MANAGER = 31, 23  # Atoms that always exist.
XSETTINGS_NAME = b"Xft/DPI"


def x_function(name, result, *arguments):
    function = getattr(x11, name)
    function.restype = result
    function.argtypes = arguments
    return function


open_display = x_function("XOpenDisplay", POINTER, POINTER)
intern_atom = x_function("XInternAtom", ID, POINTER, ctypes.c_char_p, INT)
root_window = x_function("XDefaultRootWindow", ID, POINTER)
create_window = x_function(
    "XCreateSimpleWindow", ID, POINTER, ID, INT, INT, ctypes.c_uint, ctypes.c_uint, ctypes.c_uint, ID, ID
)
change_property = x_function("XChangeProperty", INT, POINTER, ID, ID, ID, INT, INT, ctypes.c_char_p, INT)
own_selection = x_function("XSetSelectionOwner", INT, POINTER, ID, ID, ID)
sync = x_function("XSync", INT, POINTER, INT)

display = open_display(None)
root = root_window(display)
window = create_window(display, root, -10, -10, 1, 1, 0, 0, 0)
settings = intern_atom(display, b"_XSETTINGS_SETTINGS", 0)


def publish(dpi, serial):
    name = struct.pack("<BxH", 0, len(XSETTINGS_NAME)) + XSETTINGS_NAME + b"\0" * (-len(XSETTINGS_NAME) % 4)
    value = struct.pack("<BxxxII", 0, serial, 1) + name + struct.pack("<Ii", serial, dpi * 1024)
    change_property(display, window, settings, settings, 8, 0, value, len(value))
    resource = b"Xft.dpi:\t%d\n" % dpi
    change_property(display, root, RESOURCE_MANAGER, STRING, 8, 0, resource, len(resource))
    sync(display, 0)


publish(int(sys.argv[1]), 0)
own_selection(display, intern_atom(display, b"_XSETTINGS_S0", 0), window, 0)
sync(display, 0)
print("published", flush=True)
for number, line in enumerate(sys.stdin, 1):
    publish(int(line), number)
    print("published", flush=True)
