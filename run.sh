#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"

QEMU="${QEMU:-qemu-system-x86_64}"
if ! command -v "$QEMU" >/dev/null 2>&1; then
    echo "ERROR: qemu-system-x86_64 was not found in PATH." >&2
    exit 1
fi
if [ ! -f build/caspianos.iso ]; then
    echo "ERROR: build/caspianos.iso is missing. Run ./build.sh first." >&2
    exit 1
fi

if [ ! -f disk.img ]; then
    echo "Creating 64 MiB persistent virtual disk: disk.img"
    dd if=/dev/zero of=disk.img bs=1048576 count=64
fi

# Use macOS hardware virtualisation when this QEMU has it (much faster).
ACCEL=(-cpu qemu64)
if [ "$(uname -s)" = "Darwin" ] && "$QEMU" -accel help | grep -q hvf; then
    ACCEL=(-accel hvf -cpu host)
fi

exec "$QEMU" \
    -name CaspianOS \
    "${ACCEL[@]}" \
    -m 512M \
    -boot order=d \
    -drive "file=disk.img,cache=writeback,format=raw,if=ide,index=0" \
    -drive "file=build/caspianos.iso,media=cdrom,readonly=on,file.locking=off" \
    -serial stdio
