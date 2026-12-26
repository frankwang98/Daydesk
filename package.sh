#!/bin/sh
set -eu
cd "$(dirname "$0")"
contents=build/Daydesk.app/Contents
mkdir -p "$contents/MacOS"
cp Info.plist "$contents/"
cp "$1" "$contents/MacOS/Daydesk"
codesign --force --sign - build/Daydesk.app
codesign --verify --strict build/Daydesk.app
