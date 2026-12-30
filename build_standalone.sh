#!/bin/bash
set -euo pipefail

THEOS_DIR="${THEOS:-$HOME/theos}"
TOOLCHAIN="$THEOS_DIR/toolchain/linux/iphone/bin"
if [ ! -d "$TOOLCHAIN" ]; then
    TOOLCHAIN="$(dirname "$(ls "$THEOS_DIR"/toolchain/*/iphone/bin/clang 2>/dev/null | head -n 1)")"
fi
SDK="${THEOS_SDK:-$(ls -d "$THEOS_DIR"/sdks/iPhoneOS*.sdk | sort -V | tail -n 1)}"
LOGOS="$THEOS_DIR/bin/logos.pl"

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
OUT_DIR="$SCRIPT_DIR/build"
TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT

mkdir -p "$OUT_DIR"

"$LOGOS" "$SCRIPT_DIR/Tweak.x" | sed '/CydiaSubstrate/d' > "$TMP_DIR/Tweak.m"

COMMON_FLAGS=(
    -isysroot "$SDK"
    -shared
    -fobjc-arc
    -O2
    -Wall
    -fvisibility=hidden
    -DIGIMMORTAL_JAILED=1
    -I"$SCRIPT_DIR/jailed_include"
    -I"$SCRIPT_DIR"
    -Wno-deprecated-declarations
    -Wno-unused-function
    -framework Foundation
    -framework CoreFoundation
    -framework UIKit
    -lobjc
    -install_name @rpath/IGImmortal.dylib
)

echo "Compiling IGImmortal arm64..."
"$TOOLCHAIN/clang" -target arm64-apple-ios14.0 "${COMMON_FLAGS[@]}" \
    "$TMP_DIR/Tweak.m" "$SCRIPT_DIR/JailedHook.m" "$SCRIPT_DIR/IGAlertHelpers.m" \
    -o "$TMP_DIR/IGImmortal_arm64.dylib"

echo "Compiling IGImmortal arm64e..."
"$TOOLCHAIN/clang" -target arm64e-apple-ios14.0 "${COMMON_FLAGS[@]}" \
    "$TMP_DIR/Tweak.m" "$SCRIPT_DIR/JailedHook.m" "$SCRIPT_DIR/IGAlertHelpers.m" \
    -o "$TMP_DIR/IGImmortal_arm64e.dylib"

echo "Creating universal & thin arm64 dylibs & ad-hoc signing..."
LDID="$(command -v ldid || true)"
if [ -z "$LDID" ] && [ -x "$TOOLCHAIN/ldid" ]; then
    LDID="$TOOLCHAIN/ldid"
fi
if [ -z "$LDID" ]; then
    echo "Error: ldid not found on PATH or in $TOOLCHAIN" >&2
    exit 1
fi
cp -f "$TMP_DIR/IGImmortal_arm64.dylib" "$OUT_DIR/IGImmortal_arm64.dylib"
"$LDID" -S "$OUT_DIR/IGImmortal_arm64.dylib"
"$TOOLCHAIN/lipo" -create "$TMP_DIR/IGImmortal_arm64.dylib" "$TMP_DIR/IGImmortal_arm64e.dylib" \
    -output "$OUT_DIR/IGImmortal_TrollStore.dylib"
"$LDID" -S "$OUT_DIR/IGImmortal_TrollStore.dylib"

echo "Verifying linkage & architectures..."
"$TOOLCHAIN/lipo" -info "$OUT_DIR/IGImmortal_TrollStore.dylib" "$OUT_DIR/IGImmortal_arm64.dylib"
"$TOOLCHAIN/otool" -L "$OUT_DIR/IGImmortal_TrollStore.dylib"
ls -lh "$OUT_DIR/IGImmortal_TrollStore.dylib" "$OUT_DIR/IGImmortal_arm64.dylib"
