#!/bin/bash
set -euo pipefail

export THEOS="${THEOS:-$HOME/theos}"
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"

TMP_DIR="$(mktemp -d /tmp/igimmortal_build.XXXXXX)"
trap 'rm -rf "$TMP_DIR"' EXIT

cp -a "$ROOT_DIR"/{Makefile,control,IGImmortal.plist,Tweak.x,IGImmortalShared.h,IGVersionRuntime.h,IGAlertHelpers.h,IGAlertHelpers.m,JailedHook.h,JailedHook.m,layout,Preferences} "$TMP_DIR/"

pushd "$TMP_DIR" >/dev/null
make clean && make package FINALPACKAGE=1
make clean && make package FINALPACKAGE=1 ROOTFUL=1
popd >/dev/null

mkdir -p "$ROOT_DIR/packages"
rm -f "$ROOT_DIR"/packages/*.deb
cp -f "$TMP_DIR"/packages/*.deb "$ROOT_DIR/packages/"

"$ROOT_DIR/build_standalone.sh"

ls -lh "$ROOT_DIR"/packages/*.deb "$ROOT_DIR"/build/*.dylib
for deb in "$ROOT_DIR"/packages/*.deb; do
    echo "=== $deb ==="
    listing="$(dpkg-deb -c "$deb")"
    echo "$listing"
    for required in \
        "Library/PreferenceBundles/IGImmortalPrefs.bundle/Info.plist" \
        "Library/PreferenceBundles/IGImmortalPrefs.bundle/IGImmortalPrefs" \
        "Library/PreferenceBundles/IGImmortalPrefs.bundle/Root.plist" \
        "Library/PreferenceLoader/Preferences/IGImmortal.plist"; do
        echo "$listing" | grep -q "$required" || { echo "[FAIL] Missing $required in $deb" >&2; exit 1; }
    done
done
