#!/bin/sh
# Puts octowarp and every library it needs in one AppImage. Needs linuxdeploy and patchelf:
#   packaging/package-linux.sh build OctoWarp-Linux-x86_64.AppImage
set -e
resources=$(dirname "$0")/../resources
app=$(mktemp -d)/OctoWarp.AppDir
trap 'rm -rf "$(dirname "$app")"' EXIT
from=$(${QTPATHS:-qtpaths6} --query QT_INSTALL_PLUGINS)
to=$app/usr/plugins
mkdir -p "$app/usr/bin" "$to"
printf '[Paths]\nPrefix=..\nPlugins=plugins\n' > "$app/usr/bin/qt.conf"
# Plugins are loaded by name at run time, so no tool can find them by itself.
for item in platforms/libqxcb.so platforms/libqoffscreen.so 'platforms/libqwayland*.so' \
  platformthemes/libqxdgdesktopportal.so 'platforminputcontexts/*.so' 'xcbglintegrations/*.so' \
  'imageformats/*.so' 'iconengines/*.so' 'tls/*.so' \
  'wayland-*-client/*.so' 'wayland-shell-integration/*.so'; do
  for file in "$from"/$item; do
    [ -e "$file" ] || continue
    folder=$to/$(basename "$(dirname "$file")")
    mkdir -p "$folder"
    cp -L "$file" "$folder/"
    patchelf --set-rpath '$ORIGIN/../../lib' "$folder/$(basename "$file")"
  done
done
for name in platforms/libqxcb.so platforms/libqoffscreen.so platformthemes/libqxdgdesktopportal.so tls/libqopensslbackend.so; do
  [ -e "$to/$name" ] || { echo "Missing Qt plugin: $name" >&2; exit 1; }
done
ls "$to"/platforms/libqwayland*.so "$to"/wayland-shell-integration/*.so > /dev/null
set --  "$1" "$2" $(for folder in "$to"/*/; do echo "--deploy-deps-only=$folder"; done)
binary=$1/octowarp out=$2
shift 2
# Qt opens OpenSSL by name as well. libOpenGL is missing on some systems that do have OpenGL.
for name in libssl.so.3 libcrypto.so.3 libOpenGL.so.0; do
  set -- "$@" --library "$(ldconfig -p | sed -n "s/.*$name .*x86-64.* => //p" | head -n 1)"
done
LDAI_OUTPUT=$out OUTPUT=$out "${LINUXDEPLOY:-linuxdeploy}" --appdir "$app" --executable "$binary" \
  --desktop-file "$resources/octowarp.desktop" --icon-file "$resources/octowarp.png" "$@" --output appimage
chmod +x "$out"
