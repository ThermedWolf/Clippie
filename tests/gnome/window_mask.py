"""Asks X how high the visible part of a window is: GNOME itself does not tell."""

import ctypes

x11, extensions = ctypes.CDLL("libX11.so.6"), ctypes.CDLL("libXext.so.6")
POINTER, ID, INT = ctypes.c_void_p, ctypes.c_ulong, ctypes.c_int
SHAPE_BOUNDING = 0


class Rectangle(ctypes.Structure):
    _fields_ = [("x", ctypes.c_short), ("y", ctypes.c_short), ("width", ctypes.c_ushort), ("height", ctypes.c_ushort)]


def x_function(library, name, result, *arguments):
    function = getattr(library, name)
    function.restype = result
    function.argtypes = arguments
    return function


open_display = x_function(x11, "XOpenDisplay", POINTER, POINTER)
root_window = x_function(x11, "XDefaultRootWindow", ID, POINTER)
query_tree = x_function(x11, "XQueryTree", INT, POINTER, ID, *[POINTER] * 4)
fetch_name = x_function(x11, "XFetchName", INT, POINTER, ID, POINTER)
free = x_function(x11, "XFree", INT, POINTER)
get_rectangles = x_function(
    extensions, "XShapeGetRectangles", ctypes.POINTER(Rectangle), POINTER, ID, INT, POINTER, POINTER
)


class WindowMask:
    def __init__(self, title):
        self.display = open_display(None)
        root, parent, windows, count = ID(), ID(), ctypes.POINTER(ID)(), ctypes.c_uint()
        query_tree(self.display, root_window(self.display), *map(ctypes.byref, (root, parent, windows, count)))
        self.window = next(windows[i] for i in range(count.value) if self._name(windows[i]) == title.encode())

    def _name(self, window):
        name = ctypes.c_char_p()
        fetch_name(self.display, window, ctypes.byref(name))
        return name.value

    def height(self):
        count, ordering = INT(), INT()
        found = get_rectangles(self.display, self.window, SHAPE_BOUNDING, ctypes.byref(count), ctypes.byref(ordering))
        bottom = max((found[i].y + found[i].height for i in range(count.value)), default=0)
        free(found)
        return bottom
