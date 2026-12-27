# Pre-release validation checklist

Run this after installing the required macOS build tools and rebuilding the ISO.

## Boot and display

- [ ] Limine boots the new ISO in both BIOS and UEFI QEMU modes.
- [ ] Boot proceeds when COM1 serial output is unavailable.
- [ ] Framebuffer initializes at the selected resolution.
- [ ] No panic or unexpected exception appears during startup.
- [ ] COM1 serial output remains usable for diagnostics.

## Input

- [ ] PS/2 keyboard: letters, digits, Shift, Caps Lock, Ctrl, arrows, Backspace.
- [ ] PS/2 mouse: movement, left/right buttons, wheel.
- [ ] Window drag, focus, minimize, maximize, and close.

## Storage and filesystem

- [ ] Disk is detected as primary-master ATA.
- [ ] Format only a disposable test disk image.
- [ ] Create, read, overwrite, rename, copy, and delete files.
- [ ] Test empty files, maximum-length names, nested logical names, and rejected traversal names.
- [ ] Reboot and confirm expected files persist.
- [ ] Test a second file write after a failed/invalid operation.

## Desktop applications

- [ ] Terminal: command history, help, file commands, `drivers`, and `pci`.
- [ ] File Manager: open, create, rename, delete/trash, restore.
- [ ] Notepad: edit, save, reopen, Save As, scrolling.
- [ ] Calculator: mouse and keyboard operations, divide by zero.
- [ ] Clock: date/time display and timezone settings.
- [ ] Settings: theme, accent, wallpaper, timezone, user creation.
- [ ] Logout/login and password changes.
- [ ] Installer behavior on a disposable disk only.

## Final checks

- [ ] Test at more than one framebuffer resolution.
- [ ] Test with no disk attached.
- [ ] Test with no mouse attached if QEMU configuration allows it.
- [ ] Back up `disk.img` before every filesystem test cycle.
- [ ] Do not call the build production-ready until real hardware testing and the known limitations are addressed.
