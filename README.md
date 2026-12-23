# Yermuki-ps5

**Native Sega Saturn shell / emulator for PlayStation 5**

Homebrew title (`PPSA12134`) with an on-screen menu, DualSense navigation, audio, assets/themes, and an integrated Saturn core path. Built as a native PS5 application (`eboot.bin`) and shipped as an installable **fpkg**.

| | |
|---|---|
| **Title ID** | `PPSA12134` |
| **Content ID** | `IV0000-PPSA12134_00-YERMUKI000000001` |
| **Platform** | PlayStation 5 (homebrew / jailbreak environment) |
| **Author** | [kimiboy1](https://github.com/kimiboy1) |
| **License** | [MIT](LICENSE) (see third-party notes in `LICENSE`) |
| **Releases** | [Download pkg](https://github.com/kimiboy1/Yermuki-ps5/releases) |

> Not an official Sony or Sega product. Requires a console with a working homebrew stack.

---

## Features

- Native PS5 title (home screen launcher, not a browser payload)
- On-screen **menu** UI and navigation
- **DualSense** input (buttons + sticks)
- **Audio** (system / UI path; see [Known issues](#known-issues))
- Game library UI, covers, folder icons, multiple **themes**
- Saturn core integration (`emu_runner` + core library in the full native build)
- `sce_sys` metadata, icons, and `libc.prx` layout for title install / fpkg

---

## Screenshots

Add 1–2 photos from your TV here (menu + in-game or game list). Example:

```text
docs/screenshots/menu.jpg
docs/screenshots/ingame.jpg
```

Then embed:

```markdown
![Menu](docs/screenshots/menu.jpg)
![In-game](docs/screenshots/ingame.jpg)
```

UI source assets (icons, themes) live under `assets/`.

---

## Install

### fpkg (recommended)

1. Open the [Releases](https://github.com/kimiboy1/Yermuki-ps5/releases) page.
2. Download the `.pkg`.
3. Install it with your usual fpkg installer on a jailbroken PS5.
4. Launch **Yermuki** from the home screen (Games).

### Raw title tree

```text
/data/homebrew/PPSA12134/
  eboot.bin
  sce_module/
    libc.prx
  sce_sys/
    param.json
    icon0.png
    pic0.png   # optional
  assets/
  ...
```

- Prefer a **single** copy of the title (avoid USB + internal duplicates).
- Load your kernel homebrew patches / host (e.g. ShadowMount+) **before** starting the app.
- `libc.prx` must match what your build/runtime expects.

---

## Controls

| Action | DualSense (typical) |
|--------|---------------------|
| Navigate | D-Pad / left stick |
| Confirm | Cross |
| Back | Circle |
| In-game | Per core / settings |

Bindings can vary by build; check **Settings** in the menu when available.

---

## Known issues

- **In-game sound** — known problem with audio inside games. **Not critical**: titles can still run. Playback may be missing, wrong, or incomplete depending on the game. UI / system audio may still work. Fixes welcome via PR.
- Always use game dumps you are legally allowed to use.

---

## Repository layout

```text
Yermuki-ps5/
  Makefile / Makefile.native   # lighter native (pad / assets / Phase B)
  build_native.sh              # full native pipeline (Vulkan tooling + core)
  src/
    main_native.c              # Phase B entry
    main_console.c             # full console UI entry
    ui_ps5.c / menu.c          # UI + menu
    pad.c                      # DualSense
    sound_ps5.c                # audio
    emu_runner.c               # core run loop
    core_loader.c              # core load helpers
    assets.c / notify.c / ...
  include/                     # yermuki.h, ui_ps5.h, libretro.h, ...
  assets/                      # menu art, themes, icons
  sce_sys/                     # param.json, icons
  sce_module/                  # libc.prx (as shipped in tree)
  scripts/send.sh
  out/                         # build intermediates / stubs
```

---

## Building

You need a PS5 native toolchain environment (Prospero-oriented clang, linker/sign tools, and for the full path the PS5 Vulkan / native tooling used by `build_native.sh`).

### Phase B (pad + assets) — `Makefile.native`

```bash
export PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk   # or your path
export PS5LINK_SDK=$HOME/ps5link-sdk
export SHARPPROSPERO=$HOME/SharpProspero

make -f Makefile.native objects
make -f Makefile.native link    # must show dynwriter:
make -f Makefile.native sign
make -f Makefile.native package
```

`crt1_ps5.o` is linked first via `link_real`; then `self --sign` produces `dist/PPSA12134/eboot.bin`.

### Full native + Saturn core — `build_native.sh`

This path expects:

- PS5 Vulkan / native template deps (`PS5_Vulkan`, `ps5-native-tool`, RADV link scripts)
- Beetle Saturn (or your) static core library, e.g. `libsaturn_engine.a`
- Paths at the top of `build_native.sh` adjusted to your machine

```bash
chmod +x build_native.sh
./build_native.sh
# → dist/PPSA12134/eboot.bin + sce_module/libc.prx
```

Then copy `sce_sys/`, `assets/`, and pack **fpkg** with your packaging tools.

---

## Status

- [x] Native `eboot.bin` title
- [x] Menu UI and navigation
- [x] DualSense
- [x] Themes / assets
- [x] Saturn core wiring (`emu_runner` + full build script)
- [x] fpkg on [Releases](https://github.com/kimiboy1/Yermuki-ps5/releases)
- [ ] In-game audio polish (see Known issues)
- [ ] Screenshots in this README (add under `docs/screenshots/`)

---

## Disclaimer

- For **personal and educational** use on hardware you own, where homebrew is already enabled.
- You are responsible for complying with applicable law and software licenses.
- No warranty. Homebrew can crash; keep a recovery method for your setup.
- Not affiliated with Sony Interactive Entertainment or Sega.

---

## Credits

- **kimiboy1** — Yermuki-ps5
- PS5 homebrew community (payload SDK, native link/sign tools, kernel research)
- Saturn core / libretro-related upstream used in the full build

---

**Yermuki-ps5** — Sega Saturn on PS5 as a native home screen title.
