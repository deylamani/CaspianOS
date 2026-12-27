# Building CaspianOS on macOS

CaspianOS is a freestanding x86_64 kernel. A normal Apple Clang build produces
Mach-O objects, which are not suitable for this Limine/ELF kernel. Use an
x86_64 ELF cross-compiler.

## Required tools

- `x86_64-elf-gcc`
- `x86_64-elf-g++` when the kernel contains C++ app modules
- `nasm`
- `xorriso`
- QEMU (`qemu-system-x86_64`) for testing

The Limine utility and boot files are vendored in `third_party_limine/`.
The boot menu configuration and its PNG wallpaper are stored in `boot/` and
copied into the ISO by `build.sh`. The menu waits five seconds before starting
CaspianOS; use the arrow keys to select an entry and Enter to boot immediately.
Limine's 1024x768 menu and kernel resolutions fall back automatically when a
display does not offer that mode. The same ISO includes both legacy BIOS and
UEFI boot files and can be attached directly to VirtualBox or VMware. See
[VM.md](VM.md) for VM setup instructions.

Run a fast C/C++ syntax check before a full build:

```sh
./tools/check-c-sources.sh
sh tests/run-install-storage-host-tests.sh
```

Build from the project directory:

```sh
chmod +x build.sh
./build.sh
```

You can override tool names without editing the script:

```sh
CC=x86_64-elf-gcc NASM=nasm XORRISO=xorriso ./build.sh
```

The build automatically compiles `.c`, `.cc`, `.cpp`, and `.cxx` sources under
`kernel/`. Freestanding C++ apps must avoid runtime-dependent features such as
exceptions, RTTI, static constructors, or the standard library. A compatible
prebuilt x86_64 ELF object from another language can be linked with
`EXTRA_OBJECTS=/absolute/path/app.o ./build.sh`; keep that object outside
`build/`, which the script recreates.

The script checks its dependencies before deleting/recreating `build/`.
Do not run it with `sudo`; root privileges are not required.

## Run in QEMU

```sh
./run.sh
```

`disk.img` is persistent and contains the guest's virtual disk. Back it up
before testing filesystem changes. The ISO is rebuilt from source each time.

## Safely test the installer

The installer formats the complete primary-master ATA target as CaspianFS. Do
not use the repository's `disk.img`, a host disk, or any disk with data to keep.
For interactive testing, create a separate disposable raw image and attach only
that image as the primary-master disk:

```sh
test_disk="$(mktemp "${TMPDIR:-/tmp}/caspian-installer.XXXXXX")"
trap 'rm -f "$test_disk"' EXIT
qemu-img create -f raw "$test_disk" 64M
qemu-system-x86_64 \
  -name CaspianOS-installer-test -cpu qemu64 -m 512M \
  -boot order=d \
  -drive "file=$test_disk,format=raw,if=ide,index=0" \
  -drive "file=build/caspianos.iso,media=cdrom,readonly=on,file.locking=off" \
  -serial stdio
```

After confirming installation, quit QEMU, then start it again with the same
temporary image to verify that CaspianFS mounts and its seeded files persist.
The installed target is a data volume only; it is not independently bootable.
There is no installer rollback: a write failure or interruption may leave a
partially formatted/seeded target. Re-running the installer formats the whole
disk again, so use only a disposable image.
