#!/bin/bash
set -euo pipefail

# Works with the stock macOS Bash 3.2; no globstar dependency.
cd "$(dirname "$0")"

CC="${CC:-x86_64-elf-gcc}"
CXX="${CXX:-x86_64-elf-g++}"
NASM="${NASM:-nasm}"
XORRISO="${XORRISO:-xorriso}"
LIMINE="third_party_limine/limine"

need() {
    if ! command -v "$1" >/dev/null 2>&1; then
        echo "ERROR: required tool '$1' was not found in PATH." >&2
        exit 1
    fi
}

need "$CC"
need "$NASM"
need "$XORRISO"
[ -x "$LIMINE" ] || { echo "ERROR: $LIMINE is missing or not executable." >&2; exit 1; }

CFLAGS=(-std=gnu11 -Wall -Wextra -O2 -g -ffreestanding -fno-stack-protector \
    -fno-stack-check -fno-lto -fno-PIC -m64 -march=x86-64 -mno-80387 \
    -mno-mmx -mno-sse -mno-sse2 -mno-red-zone -mcmodel=kernel \
    -Wa,--noexecstack \
    -Ikernel/include)

rm -rf build
mkdir -p build/obj build/iso/boot/limine build/iso/EFI/BOOT
OBJS=()

while IFS= read -r f; do
    [ -n "$f" ] || continue
    o="build/obj/${f//\//_}.o"
    "$CC" "${CFLAGS[@]}" -c "$f" -o "$o"
    OBJS+=("$o")
done < <(find kernel -type f -name '*.c' | sort)

CPP_SOURCES="$(find kernel -type f \( -name '*.cc' -o -name '*.cpp' -o -name '*.cxx' \) | sort)"
if [ -n "$CPP_SOURCES" ]; then
    need "$CXX"
    CXXFLAGS=(-std=gnu++17 -Wall -Wextra -O2 -g -ffreestanding -fno-exceptions \
        -fno-rtti -fno-use-cxa-atexit -fno-threadsafe-statics \
        -fno-stack-protector -fno-stack-check -fno-lto -fno-PIC -m64 \
        -march=x86-64 -mno-80387 -mno-mmx -mno-sse -mno-sse2 \
        -mno-red-zone -mcmodel=kernel -Wa,--noexecstack -Ikernel/include)
    while IFS= read -r f; do
        [ -n "$f" ] || continue
        o="build/obj/${f//\//_}.o"
        "$CXX" "${CXXFLAGS[@]}" -c "$f" -o "$o"
        OBJS+=("$o")
    done <<< "$CPP_SOURCES"
fi

while IFS= read -r f; do
    [ -n "$f" ] || continue
    o="build/obj/${f//\//_}.o"
    "$NASM" -f elf64 "$f" -o "$o"
    OBJS+=("$o")
done < <(find kernel -type f -name '*.asm' | sort)

if [ -n "${EXTRA_OBJECTS:-}" ]; then
    read -r -a extra_objects <<< "$EXTRA_OBJECTS"
    for o in "${extra_objects[@]}"; do
        [ -f "$o" ] || { echo "ERROR: extra object '$o' was not found." >&2; exit 1; }
        OBJS+=("$o")
    done
fi

"$CC" "${CFLAGS[@]}" -nostdlib -static -Wl,-z,max-page-size=0x1000 \
    -Wl,-T,kernel/linker.ld "${OBJS[@]}" -o build/caspian.elf

cp build/caspian.elf build/iso/boot/
cp boot/limine.conf build/iso/boot/limine/
cp boot/caspian-boot.png build/iso/boot/limine/
cp third_party_limine/limine-bios.sys \
   third_party_limine/limine-bios-cd.bin \
   third_party_limine/limine-uefi-cd.bin build/iso/boot/limine/
cp third_party_limine/BOOTX64.EFI build/iso/EFI/BOOT/

"$XORRISO" -as mkisofs -R -r -J \
    -b boot/limine/limine-bios-cd.bin -no-emul-boot -boot-load-size 4 \
    -boot-info-table -hfsplus -apm-block-size 2048 \
    --efi-boot boot/limine/limine-uefi-cd.bin -efi-boot-part \
    --efi-boot-image --protective-msdos-label build/iso \
    -o build/caspianos.iso

"$LIMINE" bios-install build/caspianos.iso
echo "BUILD OK: build/caspianos.iso"
