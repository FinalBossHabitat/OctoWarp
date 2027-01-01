#!/bin/sh
# Puts octowarp and every library it needs in OctoWarp.app, and zips it. Needs Qt's macdeployqt:
#   packaging/package-macos.sh build OctoWarp-macOS.zip
set -e
resources=$(dirname "$0")/../resources
app=$(dirname "$2")/OctoWarp.app
rm -rf "$app"
cp -R "$1/octowarp.app" "$app"
# The icon, made from the picture that the other systems use.
icons=$(mktemp -d)/OctoWarp.iconset
trap 'rm -rf "$(dirname "$icons")"' EXIT
mkdir -p "$icons"
for size in 16 32 64 128 256 512; do
  sips -z $size $size "$resources/octowarp.png" --out "$icons/icon_${size}x${size}.png" > /dev/null
  sips -z $((size * 2)) $((size * 2)) "$resources/octowarp.png" --out "$icons/icon_${size}x${size}@2x.png" > /dev/null
done
iconutil -c icns "$icons" -o "$app/Contents/Resources/OctoWarp.icns" 2> /dev/null || rm -f "$app/Contents/Resources/OctoWarp.icns"
if [ -e "$app/Contents/Resources/OctoWarp.icns" ]; then
  /usr/libexec/PlistBuddy -c "Add :CFBundleIconFile string OctoWarp" "$app/Contents/Info.plist" 2> /dev/null || true
fi
/usr/libexec/PlistBuddy -c "Add :NSHighResolutionCapable bool true" "$app/Contents/Info.plist" 2> /dev/null || true
/usr/libexec/PlistBuddy -c "Add :NSMicrophoneUsageDescription string 'OctoWarp records sounds with the microphone.'" "$app/Contents/Info.plist" 2> /dev/null || true
/usr/libexec/PlistBuddy -c "Add :NSCameraUsageDescription string 'Projects can use the camera.'" "$app/Contents/Info.plist" 2> /dev/null || true
"${MACDEPLOYQT:-macdeployqt}" "$app"
# The offscreen plugin lets the tests run without a desktop.
plugins=$(${QTPATHS:-qtpaths6} --query QT_INSTALL_PLUGINS)
[ -e "$app/Contents/PlugIns/platforms/libqoffscreen.dylib" ] || cp "$plugins/platforms/libqoffscreen.dylib" "$app/Contents/PlugIns/platforms/"
# Libraries of Homebrew that macdeployqt did not follow would be missing on other computers.
if otool -L "$app/Contents/MacOS/octowarp" | grep -E '/(opt/homebrew|usr/local)/' > /dev/null; then
  echo "A library of Homebrew is still used:" >&2
  otool -L "$app/Contents/MacOS/octowarp" | grep -E '/(opt/homebrew|usr/local)/' >&2
  exit 1
fi
# Without a certificate the program is signed for this kind of computer only, which Apple silicon needs to start it.
codesign --force --deep --sign - "$app"
rm -f "$2"
ditto -c -k --keepParent "$app" "$2"
