# Development hardening notes

## Desktop usability update

- Added a functional global menu bar, keyboard navigation with F10/arrow keys,
  Start-key app navigation, Alt+Tab window switching, taskbar pinning, and
  consistent minimize/maximize/close actions.
- Added title-bar maximize/restore and top-edge snap, a Today quick-action
  panel, transient save/status notifications, and responsive taskbar layouts.
- Restyled the bottom taskbar as a floating Dock and added persistent left/right
  Dock placements with side-aware window work areas, Start placement, and
  edge-specific hit targets.
- Made UTC+03:30 the default timezone, with persistent 30-minute offsets and
  local clock/calendar date handling; expanded the wallpaper presets.
- Reduced redraw work with cursor-only presentation, batched dirty rectangles,
  focused-window content refreshes, and cached anti-aliased font masks.
- Added the user-facing [desktop guide](DESKTOP.md).

This source snapshot includes a focused stability pass:

- Fixed the Notepad public header so GUI scroll calls have proper prototypes.
- Added stack alignment before calling C from the x86_64 interrupt stub.
- Fixed kernel-panic stack reporting for same-privilege exceptions, where the
  CPU does not push RSP/SS.
- Added bounds checks to IRQ registration and PIT frequency setup.
- Hardened ATA LBA28 range checks against integer wraparound and made cache
  flush fail cleanly when no supported disk is present.
- Hardened CaspianFS names against overlong names, empty path components,
  `.`/`..` traversal components, malformed directory entries, null buffers,
  and allocation/read failure cleanup.
- Hardened the experimental CPK package-name parser and package database writes.
- Added heap allocation overflow and invalid-free checks.
- Added a `drivers` shell command and hardware-support documentation.
- Added a Clang C syntax-check script and improved macOS build/run preflight.
- Removed compiler warnings from the touched/checked C translation units.
- Package Center now filters packages while typing and can update installed
  packages; CPK installation extracts the `payload:` section instead of storing
  package metadata as payload.

Validation performed for this snapshot:

- `./tools/check-c-sources.sh`: all 46 C translation units passed.
- `sh tests/run-cpk-host-tests.sh`: passed.
- `sh tests/run-install-storage-host-tests.sh`: passed.
- `./build.sh`: generated the BIOS/UEFI ISO successfully. The linker emitted a
  non-fatal warning that `kernel_wm.c.o` lacks `.note.GNU-stack`.
- Final refreshed ISO booted to the kernel prompt in BIOS and UEFI QEMU. UEFI
  used a temporary NVRAM file because the packaged x86_64 vars template is
  missing.
- Diskless BIOS desktop smoke test opened Help, Storage, and System Information
  through Start; Terminal's `cpk-get list available` reported `0 package(s)`.
  Storage correctly reported no attached disk.
- A separate install/reboot test used a fresh 64 MiB disposable disk, seeded
  17 CFS entries, and verified that the rebooted live ISO mounted CFS and
  reached the desktop. The repository's persistent `disk.img` was not attached
  or modified.

Remaining validation limits:

- `cpk-get list available` was not run against the existing mounted user volume:
  its root login rejected a blank password, and no credentials were bypassed.
- The non-fatal executable-stack linker warning remains.

This is a source hardening pass, not a claim that the OS is production-ready.
