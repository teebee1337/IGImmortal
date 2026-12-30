#!/usr/bin/env python3
"""Offline logic tests for IGImmortal spoof selection, alert matching and packaging parity."""

import os
import re
import shutil
import subprocess
import sys
import tempfile
import unicodedata

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def normalize_text(raw: str) -> str:
    text = unicodedata.normalize("NFC", raw)
    replacements = {
        "\u00A0": " ", "\u202F": " ",
        "\u2018": "'", "\u2019": "'",
        "\u2010": "-", "\u2011": "-",
        "\uFF1A": ":",
    }
    for k, v in replacements.items():
        text = text.replace(k, v)
    for ch in ("\u00AD", "\u200B", "\u200C", "\u200D", "\u200E", "\u200F",
               "\u202A", "\u202B", "\u202C", "\u202D", "\u202E",
               "\u2066", "\u2067", "\u2068", "\u2069"):
        text = text.replace(ch, "")
    return text


def test_spoof_target_matrix():
    cc = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not cc:
        print("[SKIP] C compiler not on PATH; skipping native C spoof matrix test")
        return

    harness = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "IGImmortalShared.h"

static void check(const char *machine, long realMajor, long profile, const char *expV, const char *expB) {
    const char *v = NULL, *b = NULL;
    igimmortal_selectSpoofTargetC(machine, realMajor, profile, &v, &b);
    if (!v || !b || strcmp(v, expV) != 0 || strcmp(b, expB) != 0) {
        fprintf(stderr, "FAIL: machine=%s realMajor=%ld profile=%ld got=%s (%s) want=%s (%s)\n",
                machine, realMajor, profile, v ? v : "NULL", b ? b : "NULL", expV, expB);
        assert(0);
    }
}

int main(void) {
    // Auto (profile 0): device hardware cap
    check("iPhone8,1",  15, 0, "15.8.8",  "19H422");
    check("iPhone10,6", 15, 0, "16.7.16", "20H392");
    check("iPad7,5",    15, 0, "17.7.12", "21H472");
    check("iPhone11,8", 15, 0, "18.7.13", "22H401");
    check("iPad8,1",    15, 0, "26.7.5",  "23H250");
    check("iPad11,3",   16, 0, "26.7.5",  "23H250");
    check("iPad8,9",    15, 0, "27.3.1",  "24C101");
    check("iPhone14,2", 15, 0, "27.3.1",  "24C101");
    check("iPhone17,1", 18, 0, "27.3.1",  "24C101");

    // Safe (profile 1): latest patched build on real major branch
    check("iPhone14,2", 15, 1, "15.8.8",  "19H422");
    check("iPhone14,2", 16, 1, "16.7.16", "20H392");
    check("iPhone14,2", 17, 1, "17.7.2",  "21H221");
    check("iPad7,5",    17, 1, "17.7.12", "21H472");
    check("iPhone14,2", 18, 1, "18.7.13", "22H401");
    check("iPhone14,2", 26, 1, "26.7.3",  "23H131");
    check("iPad8,1",    26, 1, "26.7.5",  "23H250");
    check("iPad8,1",    27, 1, "26.7.5",  "23H250");
    check("iPhone14,2", 27, 1, "27.3.1",  "24C101");
    return 0;
}
'''
    with tempfile.TemporaryDirectory() as td:
        src = os.path.join(td, "test_spoof.c")
        exe = os.path.join(td, "test_spoof")
        with open(src, "w", encoding="utf-8", newline="\n") as f:
            f.write(harness)
        subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", ROOT, src, "-o", exe], check=True)
        subprocess.run([exe], check=True)
    print("[PASS] Spoof target matrix (Auto & Safe profiles across 18 device/OS cases)")


def test_alert_phrases():
    alert_path = os.path.join(ROOT, "IGAlertHelpers.m")
    with open(alert_path, "r", encoding="utf-8") as f:
        src = f.read()

    m = re.search(r"kIG_OSAlertPhrases\[\]\s*=\s*\{(.*?)\};", src, re.S)
    assert m, "Could not locate kIG_OSAlertPhrases in IGAlertHelpers.m"
    phrases = [normalize_text(p).lower() for p in re.findall(r'"((?:[^"\\]|\\.)*)"', m.group(1))]
    assert len(phrases) >= 40, f"Unexpectedly few alert phrases: {len(phrases)}"

    def matches_alert(text: str) -> bool:
        norm = normalize_text(text).lower()
        if any(p in norm for p in phrases):
            return True
        apple_os = any(k in norm for k in ("iphone", "ipad", "ios"))
        sw_upd = any(k in norm for k in (
            "software update", "تحديث البرنامج", "yazılım güncelleme",
            "actualización de software", "atualização de software",
            "mise à jour logicielle", "softwareupdate", "обновление по",
        ))
        upd_now = any(k in norm for k in (
            "update now", "تحديث الآن", "şimdi güncelle",
            "actualizar ahora", "atualizar agora",
            "mettre à jour maintenant", "jetzt aktualisieren", "обновить сейчас",
        ))
        return apple_os and sw_upd and upd_now

    positives = [
        "Security alert: Update iPhone",
        "Security alert\uFF1A\u00A0Update\u200B your iPhone",
        "Attackers may be exploiting a security issue in your iPhone\u2019s software.",
        "تنبيه أمان: تحديث iPhone\u200F",
        "Güvenlik uyarısı: iPhone'unuzu güncelleyin",
        "Alerte de sécurité\u202F: mettez à jour votre iPhone",
        "安全警报：更新 iPhone",
        "Open Settings > General > Software Update on your iPhone and tap Update Now.",
    ]
    for sample in positives:
        assert matches_alert(sample), f"Expected OS security alert match for: {sample!r}"

    negatives = [
        "Security alert: New login from iPhone 13 Pro in Istanbul",
        "Enter the 6-digit login code we sent to your iPhone.",
        "Two-factor authentication is required to log in.",
        "Suspicious login attempt detected. Was this you?",
        "Your password was changed. Tap to review your account security.",
        "Update your Instagram app to access new messaging features.",
        "iPhone backup complete. No update required.",
    ]
    for sample in negatives:
        assert not matches_alert(sample), f"False positive OS security alert match for: {sample!r}"

    print(f"[PASS] Alert phrase matching ({len(phrases)} phrases, {len(positives)} positives, {len(negatives)} negatives)")


def test_release_naming_parity():
    with open(os.path.join(ROOT, "README.md"), "r", encoding="utf-8") as f:
        readme = f.read()
    with open(os.path.join(ROOT, "build_standalone.sh"), "r", encoding="utf-8") as f:
        build_sh = f.read()
    assert "IGImmortal_TrollStore.dylib" in readme
    assert "IGImmortal_TrollStore.dylib" in build_sh
    print("[PASS] TrollStore dylib filename parity between README.md and build_standalone.sh")


def main():
    test_spoof_target_matrix()
    test_alert_phrases()
    test_release_naming_parity()
    print("[PASS] All IGImmortal offline logic tests passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
