<p align="center">
  <img src="assets/icon.png" width="96" height="96" alt="IGImmortal icon">
</p>

<h1 align="center">IGImmortal</h1>

<p align="center">
  Spoofs the iOS version and build reported by <strong>Instagram</strong> while keeping your real iOS runtime intact, dismisses "Update iPhone / iPad" security prompts and blocks jailbreak and App Attest OS-version leaks.
</p>

<p align="center">
  <a href="https://teebee1337.github.io/">APT Repo</a> &middot;
  <a href="https://github.com/teebee1337/IGImmortal/releases">Releases</a>
</p>

<p align="center">
  <a href="https://buymeacoffee.com/turkbro" target="_blank"><img src="https://cdn.buymeacoffee.com/buttons/v2/default-yellow.png" alt="Buy Me A Coffee" height="40"></a>
</p>

Rootless (iOS 15+, patch with RootHide Patcher on RootHide/Relaxin), rootful (iOS 14+) and TrollStore (`arm64` / `arm64e`). Zero in-app Instagram UI, so it coexists cleanly with other Instagram tweaks.

## Install

- **APT Repo (Recommended):** Add `https://teebee1337.github.io/` in Sileo, Zebra or Cydia, install **IGImmortal**, respring and restart Instagram.
- **Manual `.deb`:** Install the rootless (`iphoneos-arm64`) or rootful (`iphoneos-arm`) `.deb` from [Releases](https://github.com/teebee1337/IGImmortal/releases), respring and restart Instagram.
- **TrollStore:** Inject `IGImmortal_TrollStore.dylib` from [Releases](https://github.com/teebee1337/IGImmortal/releases) with **TrollFools** or `cyan`. (Full intra-framework C hooking requires a jailbreak; jailed mode still covers `sysctl`, `SystemVersion.plist`, HTTP/WebView `User-Agent`, App Attest and alert dismissal.)

## Settings & Overrides

- **Jailbroken:** Open **Settings > IGImmortal** to toggle the tweak, switch between **Auto** and **Safe** profiles or enter a custom iOS version and build, then restart Instagram.
- **File overrides (also for TrollStore):** Drop optional files in Instagram's `Documents` folder and relaunch:
  - `IGImmortal.disabled` (empty): disable temporarily.
  - `IGImmortal.spoof` (`<version> <build>`, e.g. `27.3.2 24C105`): custom spoof target.
  - `IGImmortal.verify` (empty): write a runtime check to `Documents/IGImmortal_verify.txt`.

## Build

```bash
./scripts/build_release.sh
python3 tests/check_hooks.py /path/to/Instagram_decrypted.ipa
```
