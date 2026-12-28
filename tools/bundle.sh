#!/bin/sh
# Assembles the Blood build of the game as build/cavedive.app: SDL if it is out of date, then the program, then its files.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
app=$root/build/cavedive.app/Contents
export PATH="$HOME/.blood/bin:$PATH"

"$root/tools/build_sdl.sh"
mkdir -p "$app/MacOS" "$app/Resources/sounds"
cd "$root" # package.blood's -Lbuild/sdl is relative to it
blood build cave.main -o "$app/MacOS/cavedive"

cp "$root/assets/atlas.png" "$root/assets/sev_blade.png" "$app/Resources/"
rm -f "$app/Resources/sounds/"*.wav # or a sound that was removed would stay
cp "$root/assets/sounds/"*.wav "$app/Resources/sounds/"

cat > "$app/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple Computer//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>CFBundleDevelopmentRegion</key>
	<string>English</string>
	<key>CFBundleExecutable</key>
	<string>cavedive</string>
	<key>CFBundleGetInfoString</key>
	<string></string>
	<key>CFBundleIconFile</key>
	<string></string>
	<key>CFBundleIdentifier</key>
	<string>cavedive.blood</string>
	<key>CFBundleInfoDictionaryVersion</key>
	<string>6.0</string>
	<key>CFBundleLongVersionString</key>
	<string></string>
	<key>CFBundleName</key>
	<string>cavedive-blood</string>
	<key>CFBundlePackageType</key>
	<string>APPL</string>
	<key>CFBundleShortVersionString</key>
	<string></string>
	<key>CFBundleSignature</key>
	<string>????</string>
	<key>CFBundleVersion</key>
	<string></string>
	<key>CSResourcesFileMapped</key>
	<true/>
	<key>NSHumanReadableCopyright</key>
	<string></string>
</dict>
</plist>
PLIST
echo "built: $root/build/cavedive.app"
