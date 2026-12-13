#!/bin/sh
# Builds gpu-release.so against the installed Hyprland headers. The gpu script runs it by itself.
cd "$(dirname "$(readlink -f "$0")")" || exit 1
H=${HYPRLAND_INCLUDE:-/usr/include/hyprland}
I=/usr/include
exec ${CXX:-g++} -shared -fPIC -O2 -std=c++26 -w -I$H -I$H/src -I$H/protocols \
  -I$I/pixman-1 -I$I/libdrm -I$I/pango-1.0 -I$I/cairo -I$I/glib-2.0 -I/usr/lib/glib-2.0/include -I$I/harfbuzz -I$I/freetype2 \
  main.cpp -o "${1:-gpu-release.so}"
