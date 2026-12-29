#!/bin/bash
# Starts GNOME without a screen and runs gnome_tests.py in it. bin/ubuntu calls it.
set -euo pipefail
export XDG_RUNTIME_DIR=/run/user/1000 XDG_SESSION_TYPE=wayland XDG_CURRENT_DESKTOP=ubuntu:GNOME
export GNOME_SHELL_SESSION_MODE=ubuntu LIBGL_ALWAYS_SOFTWARE=1 GSK_RENDERER=cairo GTK_A11Y=none
cd ~
mkdir -p Desktop

if [ -z "${1:-}" ]; then
    exec timeout 300 dbus-run-session -- "$0" inside
fi

rm -f "$XDG_RUNTIME_DIR"/.mutter-Xwaylandauth.* "$XDG_RUNTIME_DIR"/wayland-0*
gsettings set org.gnome.shell welcome-dialog-last-shown-version 99
# The icons on the desktop need services that a container lacks, and start over and over.
gsettings set org.gnome.shell disabled-extensions "['ding@rastersoft.com']"
gnome-shell --headless --virtual-monitor "${MONITOR:-1920x1080}" --unsafe-mode >/tmp/gnome-shell.log 2>&1 &
until [ -S "$XDG_RUNTIME_DIR/wayland-0" ]; do sleep 0.2; done
export WAYLAND_DISPLAY=wayland-0 DISPLAY=:0
XAUTHORITY=$(find "$XDG_RUNTIME_DIR" -name '.mutter-Xwaylandauth.*' | head -1)
export XAUTHORITY
status=0
python3 "$(dirname "$0")/gnome_tests.py" || status=$?
[ "$status" -eq 0 ] || grep -iE 'clippie|JS ERROR' /tmp/gnome-shell.log | head -40 || true
exit "$status"
