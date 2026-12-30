#!/usr/bin/env python3
"""Offline hook, C-symbol, ARM64 stub-safety and packaging checker for IGImmortal."""

import os
import plistlib
import re
import struct
import sys
import zipfile

MH_MAGIC_64 = 0xFEEDFACF
CPU_TYPE_ARM64 = 0x0100000C
LC_SYMTAB = 0x2
LC_SEGMENT_64 = 0x19

SYSTEM_CLASSES = {
    "NSObject", "NSDictionary", "NSMutableDictionary", "NSData", "NSMutableData",
    "NSMutableURLRequest", "NSURLSessionConfiguration", "__NSCFURLSessionConfiguration",
    "UIView", "UIViewController", "UIAlertController",
    "UINavigationController", "WKWebView", "WKWebViewConfiguration", "DCAppAttestService",
}

OPTIONAL_APP_CLASSES = {
    "METATerminationReporterTerminationReportMetricData",
}

SYSTEM_C_SYMBOLS = {
    "sysctlbyname", "sysctl", "fopen", "fopen$DARWIN_EXTSN", "CFReadStreamCreateWithFile",
}

LF_CHECK_FILES = [
    "Makefile", "control", "IGImmortal.plist", "Tweak.x",
    "IGImmortalShared.h", "IGVersionRuntime.h",
    "IGAlertHelpers.h", "IGAlertHelpers.m",
    "JailedHook.h", "JailedHook.m",
    "jailed_include/substrate.h",
    "Preferences/Makefile",
    "Preferences/IGImmortalListController.m",
    "Preferences/Resources/Info.plist",
    "Preferences/Resources/Root.plist",
    "layout/Library/PreferenceLoader/Preferences/IGImmortal.plist",
    "build_standalone.sh", "scripts/build_release.sh",
    "tests/check_hooks.py", "tests/test_logic.py",
]


def strip_comments(src: str) -> str:
    src = re.sub(r"/\*.*?\*/", "", src, flags=re.S)
    src = re.sub(r"//.*", "", src)
    return src


def parse_logos_hooks(path: str):
    with open(path, "r", encoding="utf-8") as f:
        text = strip_comments(f.read())
    hooks = []
    cur_class = None
    cur_methods = []
    for raw in text.splitlines():
        line = raw.strip()
        if cur_class is None:
            m = re.match(r"^%hook\s+([A-Za-z_][A-Za-z0-9_]*)\b", line)
            if m:
                cur_class = m.group(1)
                cur_methods = []
            continue
        if re.match(r"^%end\b", line):
            hooks.append((cur_class, cur_methods))
            cur_class = None
            cur_methods = []
            continue
        if line.startswith("-") or line.startswith("+"):
            m = re.match(r"^([+-])\s*\([^)]*\)\s*(.+)$", line.split("{", 1)[0].strip())
            if not m:
                continue
            is_cls = m.group(1) == "+"
            rest = m.group(2).strip()
            if ":" not in rest:
                sel = re.match(r"^([A-Za-z_][A-Za-z0-9_]*)", rest).group(1)
            else:
                sel = "".join(p + ":" for p in re.findall(r"([A-Za-z_][A-Za-z0-9_]*)\s*:", rest))
            cur_methods.append((is_cls, sel))
    return hooks


def parse_rebindings(header_path: str):
    with open(header_path, "r", encoding="utf-8") as f:
        text = strip_comments(f.read())
    m = re.search(r"igimmortal_rebinding\s+rebindings\[\]\s*=\s*\{(.*?)\};", text, re.S)
    if not m:
        return []
    return re.findall(r'\{\s*"([^"]+)"\s*,', m.group(1))


def parse_safely_hooked_symbols(header_path: str):
    with open(header_path, "r", encoding="utf-8") as f:
        text = strip_comments(f.read())
    return re.findall(r'igimmortal_safelyHookSymbol\(\s*"([^"]+)"', text)


def parse_dynamic_objc_hooks(header_path: str):
    with open(header_path, "r", encoding="utf-8") as f:
        text = strip_comments(f.read())
    m = re.search(r"igimmortal_installIntegrityAndTelemetryHooks\s*\([^)]*\)\s*\{(.*?)\n\}", text, re.S)
    if not m:
        return []
    body = m.group(1)
    # Track Class var -> class name and selectors passed with that var
    var_to_cls = {}
    for vm in re.finditer(r'Class\s+(\w+)\s*=\s*NSClassFromString\(@"([^"]+)"\)', body):
        var_to_cls[vm.group(1)] = vm.group(2)
    hooks = []
    for var, cls_name in var_to_cls.items():
        if cls_name in SYSTEM_CLASSES:
            continue
        # Match helper calls or SEL declarations referencing this class variable
        sels = []
        for hm in re.finditer(rf'igimmortal_hook\w+\(\s*{re.escape(var)}\s*,\s*NSSelectorFromString\(@"([^"]+)"\)', body):
            sels.append(hm.group(1))
        block_m = re.search(rf'if\s*\(\s*{re.escape(var)}\s*\)\s*\{{(.*?)\n    \}}', body, re.S)
        if block_m:
            block = block_m.group(1)
            for sm in re.finditer(r'NSSelectorFromString\(@"([^"]+)"\)', block):
                if sm.group(1) not in sels:
                    sels.append(sm.group(1))
            for am in re.finditer(r'@\[(.*?)\]', block, re.S):
                for lit in re.findall(r'@"([^"]+)"', am.group(1)):
                    if lit not in sels:
                        sels.append(lit)
        hooks.append((cls_name, sels))
    return hooks


class MachOInspector:
    def __init__(self, data: bytes):
        self.data = data
        self.segments = []
        self.defined = {}
        self._parse()

    def _parse(self):
        magic, cputype, _sub, _ft, ncmds, _scmds, _flags, _res = struct.unpack_from("<IIIIIIII", self.data, 0)
        if magic != MH_MAGIC_64 or cputype != CPU_TYPE_ARM64:
            return
        pos = 32
        symoff = nsyms = stroff = strsize = 0
        for _ in range(ncmds):
            cmd, cmdsize = struct.unpack_from("<II", self.data, pos)
            if cmd == LC_SEGMENT_64:
                _seg, vmaddr, vmsize, fileoff, filesize = struct.unpack_from("<16sQQQQ", self.data, pos + 8)
                self.segments.append((vmaddr, vmsize, fileoff, filesize))
            elif cmd == LC_SYMTAB:
                symoff, nsyms, stroff, strsize = struct.unpack_from("<IIII", self.data, pos + 8)
            pos += cmdsize
        strtab = self.data[stroff:stroff + strsize]
        for i in range(nsyms):
            off = symoff + i * 16
            n_strx, n_type, _sect, _desc, n_value = struct.unpack_from("<IBBHQ", self.data, off)
            if (n_type & 0x0E) == 0x0E and (n_type & 0x01) and n_value:
                end = strtab.find(b"\x00", n_strx)
                name = strtab[n_strx:end].decode("utf-8", "replace") if end != -1 else ""
                if name:
                    self.defined[name] = n_value

    def vm_to_off(self, addr: int):
        for vmaddr, vmsize, fileoff, filesize in self.segments:
            if vmaddr <= addr < vmaddr + min(vmsize, filesize):
                return fileoff + (addr - vmaddr)
        return None

    def is_short_arm64_stub(self, addr: int) -> bool:
        foff = self.vm_to_off(addr)
        if foff is None or foff + 12 > len(self.data):
            return True
        insns = struct.unpack_from("<3I", self.data, foff)
        for insn in insns:
            if ((insn & 0xFC000000) == 0x14000000 or
                (insn & 0xFFFFFC1F) == 0xD61F0000 or
                (insn & 0xFEFFF800) == 0xD61F0800 or
                insn in (0xD65F03C0, 0xD65F0BFF, 0xD65F0FFF)):
                return True
        return False


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    ipa_path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(root, "Instagram_385.0.0_decrypted.ipa")
    tweak_path = os.path.join(root, "Tweak.x")
    runtime_path = os.path.join(root, "IGVersionRuntime.h")
    shared_path = os.path.join(root, "IGImmortalShared.h")
    control_path = os.path.join(root, "control")

    # 1. Version parity, control Icon, local icon/banner assets & LF line-ending check
    with open(shared_path, "r", encoding="utf-8") as f:
        m_ver = re.search(r'#define\s+IGIMMORTAL_VERSION\s+"([^"]+)"', f.read())
    with open(control_path, "r", encoding="utf-8") as f:
        control_text = f.read()
    c_ver = re.search(r"^Version:\s*(\S+)", control_text, re.M)
    c_icon = re.search(r"^Icon:\s*(\S+)", control_text, re.M)
    assert m_ver and c_ver and m_ver.group(1) == c_ver.group(1), "Version mismatch between IGImmortalShared.h and control"
    assert c_icon and c_icon.group(1).endswith("/com.turkbro.igimmortal.png"), "Missing or unexpected Icon URL in control"
    print(f"[PASS] Version parity: {m_ver.group(1)} (Icon: {c_icon.group(1)})")

    for rel_asset, expected_dim in [
        ("assets/icon.png", (180, 180)),
        ("assets/banner.png", (1200, 480)),
        ("layout/Library/PreferenceLoader/Preferences/IGImmortalIcon.png", (29, 29)),
        ("layout/Library/PreferenceLoader/Preferences/IGImmortalIcon@2x.png", (58, 58)),
        ("layout/Library/PreferenceLoader/Preferences/IGImmortalIcon@3x.png", (87, 87)),
        ("Preferences/Resources/IGImmortalIcon.png", (29, 29)),
        ("Preferences/Resources/IGImmortalIcon@2x.png", (58, 58)),
        ("Preferences/Resources/IGImmortalIcon@3x.png", (87, 87)),
    ]:
        apath = os.path.join(root, rel_asset)
        assert os.path.exists(apath), f"Missing asset: {rel_asset}"
        with open(apath, "rb") as af:
            hdr = af.read(24)
        assert hdr[:8] == b"\x89PNG\r\n\x1a\n", f"Not a valid PNG: {rel_asset}"
        aw, ah = struct.unpack(">II", hdr[16:24])
        assert (aw, ah) == expected_dim, f"Unexpected dimensions for {rel_asset}: {(aw, ah)} != {expected_dim}"
    print("[PASS] Icon, banner and Settings @1x/@2x/@3x PNG assets verified")

    prefs_info_path = os.path.join(root, "Preferences/Resources/Info.plist")
    with open(prefs_info_path, "rb") as pf:
        pinfo = plistlib.load(pf)
    assert pinfo.get("CFBundleExecutable") == "IGImmortalPrefs"
    assert pinfo.get("CFBundleIdentifier") == "com.turkbro.igimmortal.prefs"
    assert pinfo.get("CFBundlePackageType") == "BNDL"
    assert pinfo.get("NSPrincipalClass") == "IGImmortalListController"
    assert pinfo.get("CFBundleShortVersionString") == m_ver.group(1)
    prefs_entry_path = os.path.join(root, "layout/Library/PreferenceLoader/Preferences/IGImmortal.plist")
    with open(prefs_entry_path, "rb") as ef:
        pentry = plistlib.load(ef).get("entry", {})
    assert pentry.get("bundle") == "IGImmortalPrefs"
    assert pentry.get("detail") == "IGImmortalListController"
    prefs_src_path = os.path.join(root, "Preferences/IGImmortalListController.m")
    with open(prefs_src_path, "r", encoding="utf-8") as sf:
        prefs_src = strip_comments(sf.read())
    assert not re.search(r'(?<!["\\A-Za-z0-9_:@])@"', prefs_src), "IGImmortalListController.m must not use @\"...\" literals under -fno-constant-cfstrings + -Wl,-no_fixup_chains"
    print("[PASS] PreferenceBundle Info.plist, entry plist and zero-ConstantString guard verified")

    crlf_files = []
    for rel in LF_CHECK_FILES:
        fpath = os.path.join(root, rel)
        if os.path.exists(fpath) and b"\r\n" in open(fpath, "rb").read():
            crlf_files.append(rel)
    if crlf_files:
        print(f"[FAIL] CRLF line endings detected in: {', '.join(crlf_files)}")
        return 1
    print(f"[PASS] LF line endings verified ({len(LF_CHECK_FILES)} files)")

    # 2. Load Instagram + FBSharedFramework Mach-Os
    if not os.path.exists(ipa_path):
        print(f"[FAIL] IPA not found: {ipa_path}")
        return 1

    inspectors = {}
    raw_blobs = {}
    with zipfile.ZipFile(ipa_path) as z:
        for member, name in [
            ("Payload/Instagram.app/Frameworks/FBSharedFramework.framework/FBSharedFramework", "FBSharedFramework"),
            ("Payload/Instagram.app/Instagram", "Instagram"),
        ]:
            raw = z.read(member)
            raw_blobs[name] = raw
            inspectors[name] = MachOInspector(raw)

    errors = 0

    # 3. Verify parity between igimmortal_safelyHookSymbol() and rebindings[], and check ARM64 stub safety
    rebindings = parse_rebindings(runtime_path)
    inline_syms = parse_safely_hooked_symbols(runtime_path)
    if set(rebindings) != set(inline_syms):
        only_rebind = sorted(set(rebindings) - set(inline_syms))
        only_inline = sorted(set(inline_syms) - set(rebindings))
        print(f"[FAIL] Symbol parity mismatch: only_rebind={only_rebind}, only_inline={only_inline}")
        errors += 1
    else:
        print(f"[PASS] Inline hook & GOT rebinding parity ({len(rebindings)} symbols)")

    print(f"Checking {len(rebindings)} C rebindings...")
    for sym in rebindings:
        if sym in SYSTEM_C_SYMBOLS:
            print(f"  [SYS]  {sym}")
            continue
        prefixed = sym if sym.startswith("_") else "_" + sym
        found = None
        for bname, insp in inspectors.items():
            if prefixed in insp.defined:
                addr = insp.defined[prefixed]
                stub = insp.is_short_arm64_stub(addr)
                found = (bname, addr, stub)
                break
        if not found:
            print(f"  [FAIL] Missing C symbol: {sym}")
            errors += 1
        elif found[2]:
            print(f"  [FAIL] Short ARM64 stub (unsafe for inline hook): {sym} @ {found[0]}:0x{found[1]:x}")
            errors += 1
        else:
            print(f"  [OK]   {sym} -> {found[0]} @ 0x{found[1]:x} (>=16B hookable)")

    # 4. Verify %hook classes and selectors exist in binary metadata
    hooks = parse_logos_hooks(tweak_path)
    print(f"Checking {len(hooks)} %hook classes...")
    for cls_name, methods in hooks:
        if cls_name in SYSTEM_CLASSES:
            print(f"  [SYS]  {cls_name} ({len(methods)} methods)")
            continue
        cls_bytes = b"\x00" + cls_name.encode("utf-8") + b"\x00"
        found_cls = any(cls_bytes in blob for blob in raw_blobs.values())
        if not found_cls:
            print(f"  [FAIL] Missing class: {cls_name}")
            errors += 1
            continue
        for is_cls, sel in methods:
            # viewDidAppear: is inherited from UIViewController
            if sel in ("viewDidAppear:", "viewDidLoad"):
                print(f"  [OK]   {cls_name} {'+' if is_cls else '-'}{sel} (inherited UIViewController)")
                continue
            sel_bytes = sel.encode("utf-8") + b"\x00"
            if any(sel_bytes in blob for blob in raw_blobs.values()):
                print(f"  [OK]   {cls_name} {'+' if is_cls else '-'}{sel}")
            else:
                print(f"  [FAIL] Missing selector: {cls_name} {'+' if is_cls else '-'}{sel}")
                errors += 1

    # 5. Verify dynamically hooked app ObjC classes & selectors in IGVersionRuntime.h
    dyn_hooks = parse_dynamic_objc_hooks(runtime_path)
    print(f"Checking {len(dyn_hooks)} dynamic app ObjC hook classes...")
    for cls_name, sels in dyn_hooks:
        cls_bytes = b"\x00" + cls_name.encode("utf-8") + b"\x00"
        found_cls = any(cls_bytes in blob for blob in raw_blobs.values())
        optional = cls_name in OPTIONAL_APP_CLASSES
        if not found_cls:
            tag = "[OPT] " if optional else "[FAIL]"
            print(f"  {tag} Missing dynamic class: {cls_name}")
            if not optional:
                errors += 1
            continue
        for sel in sels:
            sel_bytes = b"\x00" + sel.encode("utf-8") + b"\x00"
            if any(sel_bytes in blob for blob in raw_blobs.values()):
                print(f"  [OK]   {cls_name} -{sel}")
            elif optional:
                print(f"  [OPT]  {cls_name} -{sel} (optional / stripped in this IPA)")
            else:
                print(f"  [FAIL] Missing dynamic selector: {cls_name} -{sel}")
                errors += 1

    if errors:
        print(f"[FAIL] {errors} hook verification error(s)")
        return 1
    print("[PASS] All IGImmortal hooks and C symbols verified against IPA.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
