<p align="center">
  <img src="assets/icon.png" width="96" height="96" alt="IGImmortal icon">
</p>

<h1 align="center">IGImmortal</h1>

<p align="center">
  Lightweight iOS tweak for <strong>Instagram</strong> that spoofs the reported iOS version and build to Meta's servers while keeping your real iOS runtime intact, suppresses "Update iPhone / iPad" security prompts and blocks jailbreak and App Attest OS-version leaks.
</p>

<p align="center">
  <a href="https://teebee1337.github.io/">APT Repo</a> &middot;
  <a href="https://github.com/teebee1337/IGImmortal/releases">Releases</a>
</p>

<p align="center">
  <a href="https://buymeacoffee.com/turkbro" target="_blank"><img src="https://cdn.buymeacoffee.com/buttons/v2/default-yellow.png" alt="Buy Me A Coffee" height="40"></a>
</p>

Supports rootless jailbreaks (Dopamine, palera1n, NathanLR; patch with RootHide Patcher on RootHide/Relaxin), rootful jailbreaks on iOS 14+ and jailed TrollStore injection on `arm64` / `arm64e`. Adds no in-app Instagram UI, so it sits cleanly alongside other Instagram tweaks (Rocket, SCInsta, BHInstagram, Nyx, Theta).

## Install

- **APT Repo (Recommended):** Add `https://teebee1337.github.io/` in Sileo, Zebra or Cydia ([open repo page](https://teebee1337.github.io/)), install **IGImmortal**, respring and restart Instagram.
- **Manual `.deb`:** Grab `*_iphoneos-arm64.deb` (rootless iOS 15+) or `*_iphoneos-arm.deb` (rootful iOS 14+) from [Releases](https://github.com/teebee1337/IGImmortal/releases), install in Sileo, Zebra or Filza, respring and restart Instagram.
- **Jailed (TrollStore):** Inject `IGImmortal_TrollStore.dylib` from [Releases](https://github.com/teebee1337/IGImmortal/releases) with **TrollFools**, or pack a decrypted IPA with `cyan -i Instagram.ipa -o Instagram_IGImmortal.ipa -f IGImmortal_TrollStore.dylib`. Full intra-framework C hooking requires a jailbreak (`MSHookFunction`); jailed mode still covers `sysctl`, `SystemVersion.plist`, HTTP/WebView `User-Agent`, App Events, App Attest and OS alert dismissal.

## How It Works

UIKit, Foundation and `@available` checks stay on your real iOS version so newer system APIs are never called on older firmware. Only what Instagram reports over the network (OS version and build strings, `User-Agent` headers, WebView/App Events telemetry and `SystemVersion.plist` build) is spoofed to the latest Apple-patched release for your hardware, alongside jailbreak/App Attest suppression and multi-locale OS security alert dismissal.

## Settings & Overrides

- **Jailbroken:** Configure in **Settings > IGImmortal** (enable toggle, Auto/Safe spoof profile and optional custom iOS version + build override), then restart Instagram.
- **File overrides (also works on TrollStore):** Place inside Instagram's `Documents` folder and relaunch:
  - `IGImmortal.disabled` (empty file): temporarily disable without uninstalling.
  - `IGImmortal.spoof` (`<version> <build>`, e.g. `27.3.2 24C105`): override the spoof target.
  - `IGImmortal.verify` (empty file): write a diagnostic snapshot to `Documents/IGImmortal_verify.txt`.

## Build

Requires Theos:

```bash
./scripts/build_release.sh
python3 tests/check_hooks.py /path/to/Instagram_decrypted.ipa
```
