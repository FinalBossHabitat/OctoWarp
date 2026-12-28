#!/bin/sh
# Puts octowarp.exe and every library it needs in one folder. Run in an MSYS2 shell:
#   packaging/package-windows.sh build OctoWarp
set -e
out=$2
rm -rf "$out"
mkdir -p "$out"
cp "$1/octowarp.exe" LICENSE* README.md "$out/" 2>/dev/null || cp "$1/octowarp.exe" "$out/"
deploy=$(command -v windeployqt6 || command -v windeployqt-qt6 || command -v windeployqt)
"$deploy" --release --no-translations --no-system-d3d-compiler --no-opengl-sw "$out/octowarp.exe"
# The offscreen plugin lets the tests run without a desktop.
cp "$MINGW_PREFIX/share/qt6/plugins/platforms/qoffscreen.dll" "$out/platforms/"
# windeployqt only knows Qt, so the other libraries are followed from here.
find "$out" -name '*.dll' -o -name '*.exe' | while read -r file; do ntldd -R "$file"; done |
  tr '\\' '/' | sed -n 's/.*=> \(.*\) (0x.*/\1/p' | sort -u |
  while read -r lib; do
    case $(cygpath -u "$lib") in
      "$MINGW_PREFIX"/*) cp -n "$lib" "$out/" ;;
    esac
  done
