**English** | [简体中文](README.zh-CN.md)

# Antwen Remote

A customized PlayStation Remote Play client based on [chiaki-ng](https://github.com/chiaki-ng/chiaki-ng). On top of the upstream streaming stack, it rebuilds the interface as a unified Desktop / Handheld UI and adds multi-PSN account switching, a built-in PS Store and trophy viewer, frame interpolation, and image enhancements.

Streams PlayStation 4 / PlayStation 5 consoles over both the local network and the internet.

## Features

### What's new in this fork

- **Dual-mode interface**: one UI that adapts to Desktop and Handheld modes; in Handheld mode the whole interface can be navigated with a gamepad via SDL2, no touchscreen or mouse needed
- **Multi-PSN account switcher**: save multiple PSN accounts and switch between them in one click; on Windows, PSN sign-in runs in an embedded WebView2 page, so there is no need to hunt down your account ID manually
- **Built-in PS Store**: browse the PlayStation Store inside the app, with prices across regions and store subpages
- **Trophies and friends**: view your own and your friends' profile and trophy pages, with trophy bundle view and search; PSN data syncs through a unified paginated pipeline
- **Frame interpolation and image enhancements**:
  - C2 motion-compensated frame interpolator that raises the stream frame rate to match higher-refresh displays
  - One-click Frame Mixer and an FSR sharpness slider
  - `Ctrl+O` toggles an FPS / performance HUD with baseline telemetry for diagnosing stutter
- **Standalone branding and packaging**: ships as Antwen Remote (`antwen-remote.exe` on Windows) with its own installer AppId, so it can be installed side by side with upstream chiaki-ng

### Inherited from chiaki-ng

- PS4 / PS5 Remote Play streaming, including over the internet (hole punching / relay)
- DualSense / DualShock 4 support: touchpad, gyro, vibration, and DualSense haptics and adaptive triggers
- Hardware video decoding (FFmpeg / Vulkan and more), Opus audio, microphone return with echo cancellation
- Automatic console discovery, Wake-on-LAN, and PIN pairing

## How it differs from upstream

This repository is forked from chiaki-ng **1.10.1**. The streaming protocol layer (`lib`) largely follows upstream; the customization lives in the GUI layer — the interface, PSN account / Store / trophy features, display enhancements (frame interpolation, FSR, HUD) — and in the Windows / Linux packaging and release pipeline. The upstream documentation applies to this project as well; see the [docs](docs/) directory.

## Download

Official builds are published by GitHub Actions on this repository's [Releases](https://github.com/dinghyv/antwen-chiaki-remote/releases) page:

- **Windows**: installer and portable (extract and run) builds, multiple architectures
- **Linux**: AppImage, multiple architectures

> Only download from this repository's Releases page. Downloads offered by other websites are not affiliated with this project.

## Getting started

1. Make sure the console and the device running this app are on the same local network (required for first-time pairing), and enable Remote Play on the console: `Settings → System → Remote Play`
2. Open the app and sign in to your PSN account in Settings (on Windows a WebView2 sign-in page opens; you can add multiple accounts and switch at any time)
3. The app discovers consoles on your local network automatically; select a console and enter the pairing PIN shown on its screen to register it
4. Click the console to start streaming. Press `Ctrl+O` during a session to check frame rate and performance stats

Internet Remote Play is configured the same way as upstream; see [docs/setup](docs/setup/) for details.

## Building from source

Main dependencies: CMake ≥ 3.10, a C++ compiler, Qt 6, SDL2, FFmpeg, OpenSSL, Opus, protobuf, json-c, libevent, miniupnpc, speexdsp, Vulkan. On Windows, dependencies can be provided through vcpkg (see `vcpkg.json` in the repository root) or MSYS2.

```bash
git clone --recursive https://github.com/dinghyv/antwen-chiaki-remote.git
cd antwen-chiaki-remote
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

Per-platform build and packaging instructions live in [CONTRIBUTOR_GUIDE.md](CONTRIBUTOR_GUIDE.md) and the [docs](docs/) directory; the automated Windows / Linux builds are defined in [.github/workflows](.github/workflows).

## Project layout

| Directory | Description |
| --- | --- |
| `lib/` | Streaming protocol and core library (from upstream) |
| `gui/` | Qt GUI, including this fork's dual-mode UI and PSN features |
| `cli/` | Command-line client |
| `android/`, `switch/`, `steamdeck_native/` | Other platform projects and native components (from upstream) |
| `docs/` | Usage and configuration documentation |

## Acknowledgements

- [chiaki-ng](https://github.com/chiaki-ng/chiaki-ng) — the upstream project; thanks to streetpea and all contributors
- [Chiaki](https://git.sr.ht/~thestr4ng3r/chiaki) — the original project, by Florian Märkl

## License

This project is released under the GNU General Public License v3 (GPLv3); see the [COPYING](COPYING) file in the repository root. Third-party component licenses are collected in the [LICENSES](LICENSES) directory.

## Disclaimer

This project is not affiliated with, endorsed, or certified by Sony Interactive Entertainment. PlayStation, PS4, PS5, DualSense, and DualShock are trademarks of Sony Interactive Entertainment.
