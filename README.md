# CaspianOS

CaspianOS is an experimental x86_64 hobby operating system with its own
freestanding kernel, Limine boot path, software framebuffer desktop, small
CaspianFS filesystem, and built-in applications.

## Desktop applications

- Terminal and built-in command shell
- File Manager
- Settings (theme, accent, wallpaper, timezone, account controls)
- Calculator
- Clock
- Notepad
- Help (shell command and desktop reference)
- Storage (disk and CaspianFS file overview)
- System Information (CPU, memory, storage, and uptime)
- System Monitor (memory, heap, filesystem, uptime and open windows)
- Calendar (month view, navigation by click or arrow keys)
- Paint (draw with a palette and brush sizes, saves PPM images)
- Photos (PPM image viewer with browsing and mouse-wheel navigation)
- Snake (arcade game, arrow keys / WASD)
- Package Center (browse, search, install, update, and remove `.cpk` packages)
- Recycle Bin
- About
- Installer / filesystem setup
- SDK Counter and C++ Greeting (native app ABI examples)
- Task List (local checklist saved to CaspianFS)
- Unit Converter (length, mass, and temperature)
- CSV Viewer (read-only preview of CaspianFS text files)

The installer currently initializes the entire supported primary-master ATA
disk as CaspianFS. The live ISO remains the boot medium; this does not yet
install a standalone bootable OS disk. Never select a disk containing data you
need to keep.

## Desktop UI

The desktop uses the bundled 8x8 bitmap font and software-rendered UI toolkit;
fonts and other visual assets do not need to be fetched at runtime. The Start
menu and taskbar adapt to the framebuffer size, taskbar space is shared with
open windows while preserving the clock, and new windows are kept within the
usable desktop area. The Start panel slides into view; pointer motion over
empty desktop space updates only the cursor region, while interactive hover
targets still trigger a full redraw. Mouse hover, title-bar dragging,
double-click maximize, window buttons, and keyboard shortcuts continue to use
the existing input paths.

## Build and run

See [docs/BUILD-MACOS.md](docs/BUILD-MACOS.md). The project requires an x86_64
ELF cross-compiler, NASM, and xorriso. QEMU is used for testing. The original
uploaded ISO is preserved under `previous-build' for reference only; it does
not include the hardening changes in the current source tree.

The generated ISO is also the supported VirtualBox and VMware boot artifact;
see [docs/VM.md](docs/VM.md) for BIOS/UEFI setup commands.

Package manifests, the local repository model, and `cpk-get` commands are
documented in [docs/CPK-PACKAGES.md](docs/CPK-PACKAGES.md).
The built-in native app ABI and source-bundle workflow are described in
[docs/NATIVE-APP-ABI.md](docs/NATIVE-APP-ABI.md). Debian `.deb` files are
metadata-inspection only; see [docs/DEB-INSPECTION.md](docs/DEB-INSPECTION.md).

## Hardware support

See [docs/HARDWARE-SUPPORT.md](docs/HARDWARE-SUPPORT.md) for implemented
legacy/QEMU drivers and missing device classes.

## Status

This is a learning and development project. Read
[docs/KNOWN-LIMITATIONS.md](docs/KNOWN-LIMITATIONS.md) before using its
filesystem, installer, or account features. Use a disposable QEMU image for
installer tests; do not use `disk.img` as an installer target. 
