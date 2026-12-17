# PWA Icons · WinRust

[Русский](README.ru.md) · [Latest release](https://github.com/mirsup/WinRust-PWA-Icons/releases/latest) · [Issues](https://github.com/mirsup/WinRust-PWA-Icons/issues)

See the site icon on **running web apps** instead of a row of identical Edge icons in the WinRust taskbar. This fixes missing window icon metadata, not pin matching or grouping. See [WinRust #684](https://github.com/Lemxy/WinRust/issues/684).

| Browser | Status |
| --- | --- |
| Microsoft Edge | Tested on Windows 11 x64, WinRust 0.8.4, including a packaged PWA without a shortcut. |
| Google Chrome | Shortcut detection confirmed; end-to-end window display needs testing. |
| Brave / Vivaldi | Matching code included; untested. |
| Firefox and other browsers | Not supported. |

Windows 10 x64 is untested. Open an **installed app** in its own window, not a regular tab. Wait a few seconds for topbar's icon cache. Pinning or grouping may still produce a separate button. A window that already supplies a nonempty icon is intentionally left alone.

### What runs

The native C helper checks existing windows once, then responds to shell and focus events. It matches the browser and AppUserModelID to local `.lnk` shortcuts with `--app-id=` and an `.ico`. For packaged Edge apps it can also match an installed app manifest to an icon in a local Edge profile. It sets only the window's `RelaunchIconResource`, not the shortcut or site. No extension, browsing history, page contents, network requests or polling loop.

`PwaIcons.exe --refresh` rescans after installing a new PWA. `--stop` restores icon properties still owned by the helper before exiting. If an icon is still missing, make a desktop shortcut from the browser and refresh.

## Install — choose one method

### Single-file mod (online, optional)

Save [pwa-icons.txt](https://raw.githubusercontent.com/mirsup/WinRust-PWA-Icons/main/store/pwa-icons.txt) in `%APPDATA%\WinRust\mods\`, then sign out and back in. Do not overwrite an existing mod. This is a proposed catalog entry, not an official WinRust endorsement.

The [PowerShell command](store/bootstrap.ps1) asks before downloading the unsigned **PwaIcons.exe v1.0.0** from GitHub Releases. No is the default. It checks a pinned SHA-256 before installing and before each launch. A matching cached EXE runs offline; an unexpected file is neither run nor replaced. No automatic upgrades. To remove it, delete the mod, stop the helper (`--stop`) and remove `%LOCALAPPDATA%\WinRust\PwaIcons\PwaIcons.exe` if installed this way. Pinning protects against changed assets, not a malicious mod or publisher.

### Offline mod bundled in the ZIP

1. Download **`WinRust-PWA-Icons-windows-x64.zip`** and `SHA256SUMS.txt` from [Releases](https://github.com/mirsup/WinRust-PWA-Icons/releases/latest). Compare `Get-FileHash .\WinRust-PWA-Icons-windows-x64.zip` with the SHA-256 listed for that ZIP. Do not use GitHub's *Source code* archive for installation.
2. Extract the ZIP, review the scripts, and run `./install.ps1` from PowerShell in the extracted folder as your normal Windows user. No administrator access or online installer is required. The EXE is not code-signed.
3. The script copies `PwaIcons.exe` to `%LOCALAPPDATA%\WinRust\PwaIcons\`, installs the [startup mod](mod/pwa-icons.txt) at `%APPDATA%\WinRust\mods\pwa-icons.txt` and starts the helper. WinRust's `rs-launcher` starts it on future logins.

**Manual installation:** copy the EXE and mod to those two locations, then run the EXE once. Create the directories if needed. The `.txt` file by itself does not contain, download or compile the executable. `-CompanionOnly` installs only the EXE if you manage the mod separately. `-NoStart` skips the first launch.

**Remove or upgrade:** run `./uninstall.ps1` from the same extracted ZIP before installing another version. Use `-CompanionOnly` again if appropriate. Removing just the mod stops future autostart, not a running helper. The scripts refuse to replace or delete different files. WinRust itself is not patched.

## Build and verify

With MinGW-w64, run `CC=gcc bash ./build.sh` in MSYS2 UCRT64 or `sh ./build.sh` on Linux with `x86_64-w64-mingw32-gcc`. The result is `build/PwaIcons.exe`. On Windows run `./scripts/package.ps1` then `./scripts/test.ps1` to test the ZIP in a temporary profile without launching the helper. [Actions](https://github.com/mirsup/WinRust-PWA-Icons/actions) builds on pushes to `main` and on PRs. A `v*` tag publishes the ZIP, EXE and SHA-256 checksums. CI does not test an interactive WinRust session.

Independent companion for [WinRust](https://github.com/Lemxy/WinRust), not an official component. [MIT](LICENSE). Other companions: [Native Clipboard](https://github.com/mirsup/WinRust-Native-Clipboard) · [Native Snipping Tool](https://github.com/mirsup/WinRust-Native-Snipping-Tool).
