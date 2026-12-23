#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"

SDK=~/PS5_VulkanTemplate/.deps/native/ps5-payload-sdk
VULKAN=~/PS5_Vulkan
CORE_LIB=~/beetle-saturn-41a8a4b6ea16/libsaturn_engine.a
TOOL="$VULKAN/build/host/ps5-native-tool"
NATIVE="$VULKAN/tooling/native"
export PS5_CLANG=$(command -v clang)

mkdir -p out/src out/stubs dist/PPSA12134/sce_module
cc() { PS5_PAYLOAD_SDK="$SDK" sh "$VULKAN/tooling/prospero-clang18" "$@"; }

CFLAGS="-std=c11 -O2 -I$HOME/beetle-saturn-41a8a4b6ea16/libretro-common/include -Iinclude -DYERMUKI_PS5=1 -DYERMUKI_NATIVE=1"
for src in src/main_console.c src/ui_ps5.c src/menu.c src/pad.c src/notify.c src/sound_ps5.c src/emu_runner.c; do
    cc $CFLAGS -c "$src" -o "out/${src%.c}.o"
done
cc -std=c++20 -O2 -fno-exceptions -fno-rtti -c "$NATIVE/app_crt.cpp" -o out/app_crt.o

stub() {
    local library=$1 source=$2
    cc -std=c11 -O2 -fPIC -c "$VULKAN/$source" -o "out/${library}_stub.o"
    "$SDK/bin/prospero-lld" --shared -soname "${library}.prx" -o "out/stubs/${library}.so" "out/${library}_stub.o"
}
stub libSceAgc vendor/ps5/sdk/stubs/agc_canary_link_stub.c
stub libSceAgcDriver vendor/ps5/sdk/stubs/agc_driver_canary_link_stub.c

source "$VULKAN/tools/radv-link.sh"
archive="$VULKAN/.deps/native/radv-release/lib/libvulkan_radeon.ps5.a"
radv_link_recipe "$VULKAN" "$SDK" "$archive"

"$SDK/bin/prospero-lld" "${radv_linker_script[@]}" --eh-frame-hdr "${radv_link_flags[@]}" \
  --version-script "$NATIVE/app-symbols.map" --exclude-libs=ALL --allow-multiple-definition \
  -e _start -o out/raw.elf \
  out/app_crt.o out/src/main_console.o out/src/ui_ps5.o out/src/menu.o out/src/pad.o out/src/notify.o out/src/sound_ps5.o out/src/emu_runner.o \
  "$CORE_LIB" \
  out/stubs/libSceAgc.so out/stubs/libSceAgcDriver.so \
  "${radv_link_inputs[@]}" --as-needed "$SDK"/target/lib/*.so

"$TOOL" link --in out/raw.elf --out out/eboot.elf \
  --stub-dir "$SDK/target/lib" --stub out/stubs/libSceAgc.so --stub out/stubs/libSceAgcDriver.so \
  --module-sdk 0x02000009 --companion-sdk 0x08050001 --file-name eboot.elf

"$TOOL" self --sign --in out/eboot.elf --out dist/PPSA12134/eboot.bin --magic 0x1D3D154F
cp -f "$VULKAN/runtime/libc.prx" dist/PPSA12134/sce_module/libc.prx
ls -lh dist/PPSA12134/eboot.bin
