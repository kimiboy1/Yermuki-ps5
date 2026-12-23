# Yermuki-ps5

**Native Sega Saturn shell / emulator for PlayStation 5**

Homebrew title (`PPSA12134`) with on-screen menu, DualSense navigation, audio, assets/themes, and an integrated Saturn core path. Built as a native PS5 application (`eboot.bin`) and intended for packaging as **fpkg**.

| | |
|---|---|
| **Title ID** | `PPSA12134` |
| **Content ID** | `IV0000-PPSA12134_00-YERMUKI000000001` |
| **Platform** | PlayStation 5 (homebrew / jailbreak environment) |
| **Author** | [kimiboy1](https://github.com/kimiboy1) |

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

## Screenshots / assets

UI graphics, DualSense button icons, default cover, logo, and themes live under:

```text
assets/
  btn_*.png          # DualSense prompts
  icon_*.png         # games / play / settings / folder
  cover_default.bmp
  logo.bmp
  menu_bg.bmp
  themes/theme0.bmp â¦ theme4.bmp
```

---

## Install

### fpkg

1. Install the **fpkg** with your usual installer on a jailbroken PS5.
2. Launch **Yermuki** from the home screen (Games).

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
  â¦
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
    assets.c / notify.c / â¦
  include/                     # yermuki.h, ui_ps5.h, libretro.h, â¦
  assets/                      # menu art, themes, icons
  sce_sys/                     # param.json, icons
  sce_module/                  # libc.prx (as shipped in tree)
  scripts/send.sh
  out/                         # build intermediates / stubs
```

---

## Building

You need a PS5 native toolchain environment (Prospero-oriented clang, linker/sign tools, and for the full path the PS5 Vulkan / native tooling used by `build_native.sh`).

### Phase B (pad + assets) â `Makefile.native`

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

### Full native + Saturn core â `build_native.sh`

This path expects:

- PS5 Vulkan / native template deps (`PS5_Vulkan`, `ps5-native-tool`, RADV link scripts)
- Beetle Saturn (or your) static core library, e.g. `libsaturn_engine.a`
- Paths at the top of `build_native.sh` adjusted to your machine

```bash
chmod +x build_native.sh
./build_native.sh
# â dist/PPSA12134/eboot.bin + sce_module/libc.prx
```

Then copy `sce_sys/`, `assets/`, and pack **fpkg** with your packaging tools.

---

## Known issues

- **In-game sound** â there is a known problem with audio inside games. It is **not critical** for running titles and UI; playback may be missing, wrong, or incomplete depending on the title. UI / system audio paths may still work. Fixes are welcome via PR.

---

## Status

- [x] Native `eboot.bin` title
- [x] Menu UI and navigation
- [x] DualSense
- [x] Themes / assets
- [x] Saturn core wiring (`emu_runner` + full build script)
- [x] fpkg packaging (release / local)
- [ ] In-game audio polish (see above)

---

## Disclaimer

- For **personal and educational** use on hardware you own, where homebrew is already enabled.
- You are responsible for complying with applicable law and software licenses (including game dumps you are allowed to use).
- No warranty. Homebrew can crash; keep a recovery method for your setup.
- Not affiliated with Sony Interactive Entertainment or Sega.

---

## Credits

- **kimiboy1** â Yermuki-ps5  
- PS5 homebrew community (payload SDK, native link/sign tools, kernel research)  
- Saturn core / libretro-related upstream used in the full build  

---

## License

Add the project license here. Respect upstream licenses for the Saturn core, libc stubs, and any third-party headers (e.g. stb, libretro API headers).

---

**Yermuki-ps5** â Sega Saturn on PS5 as a native home screen title.
