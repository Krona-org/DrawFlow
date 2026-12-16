#!/usr/bin/env bash
# Package a trusted local build with its matching Qt 6 runtime.
set -euo pipefail
binary=${1:-build/drawflow}
out=${2:-DrawFlow-Linux}
plugins=$(qmake6 -query QT_INSTALL_PLUGINS)
mkdir -- "$out"
mkdir "$out/lib" "$out/plugins"
install -m755 "$binary" "$out/drawflow"
for plugin in platforms/libq{xcb,offscreen,wayland}.so imageformats/libq{svg,jpeg,ico,gif}.so; do
    if [[ -f "$plugins/$plugin" ]]; then
        install -Dm755 "$plugins/$plugin" "$out/plugins/$plugin"
    fi
done
test -f "$out/plugins/platforms/libqxcb.so"
for group in wayland-decoration-client wayland-shell-integration wayland-graphics-integration-client xcbglintegrations; do
    if [[ -d "$plugins/$group" ]]; then
        cp -r "$plugins/$group" "$out/plugins/"
    fi
done
ldd "$binary" "$out"/plugins/*/*.so | awk '/libQt6.* => \// {print $3}' | sort -u |
while read -r lib; do
    cp -L "$lib" "$out/lib/"
done
printf '[Paths]\nPlugins=plugins\n' > "$out/qt.conf"
cat > "$out/DrawFlow" <<'LAUNCH'
#!/bin/sh
set -eu
root=$(dirname "$(readlink -f "$0")")
export LD_LIBRARY_PATH="$root/lib"
export QT_PLUGIN_PATH="$root/plugins"
unset QT_QPA_PLATFORM_PLUGIN_PATH
exec "$root/drawflow" "$@"
LAUNCH
chmod +x "$out/DrawFlow"
QT_QPA_PLATFORM=offscreen "$out/DrawFlow" --screenshot "$out/preview.png"
test -s "$out/preview.png"
