# RoyalSpoofer

HWID spoofer for Windows with a native DirectX 11 interface, KeyAuth licensing and built-in auto-update.

## Build

```
build.bat
```

Requires Visual Studio (MSVC) + Windows SDK. Output: `build\RoyalSpoofer.exe`.

## Release / auto-update

The application checks `version.txt` (raw, branch `main`) on startup and every 20 minutes.
If a newer version is published it shows an update banner; accepting it downloads
`RoyalSpoofer.exe` from the same branch, replaces the installed copy and restarts.

Publish a new version with:

```
powershell -ExecutionPolicy Bypass -File tools\publish.ps1 -Version 1.0.1 -Message "what changed"
```

The script bumps `ROYAL_VERSION` in `src/main.cpp`, rebuilds, writes `version.txt`,
copies the binary to the repo root and pushes everything.
