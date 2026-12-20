#!/bin/bash
set -eu
cd "$(dirname "$0")"
app="Tandem.app"
mkdir -p "$app/Contents/MacOS"
mkdir -p "$app/Contents/Resources"
cp Tandem.icns "$app/Contents/Resources/"
cp Info.plist "$app/Contents/"
xcrun clang -Os -arch arm64 -arch x86_64 -mmacosx-version-min=11.0 -fno-objc-arc -Wno-deprecated-declarations -framework ServiceManagement -framework Cocoa -framework IOKit -framework CoreFoundation Tandem.m -o "$app/Contents/MacOS/Tandem"
codesign --force --sign - "$app"
codesign --verify --strict "$app"
