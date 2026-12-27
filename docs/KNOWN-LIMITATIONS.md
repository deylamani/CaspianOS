# Known limitations and safety notes

- CaspianOS is a development kernel. It is not suitable for important data or
  daily-driver use.
- CaspianFS v1 is a small flat file store with logical slash-separated names,
  a fixed directory, contiguous extents, and no journaling. A power loss during
  metadata updates can still lose data.
- The current account database stores passwords as plain text in CaspianFS.
  Do not reuse real passwords or treat the login screen as a security boundary.
- There is no process scheduler, userspace, privilege separation, or memory
  isolation yet. The desktop applications run in kernel space.
- The ATA driver currently targets a primary-master legacy ATA device using
  polling and LBA28 commands. Other storage controllers are not supported.
- The installer formats the whole detected primary-master ATA device as
  CaspianFS; it does not preserve partitions or install Limine, a kernel image,
  or a boot menu onto that disk. Keep booting from the live ISO. Use only a
  disposable QEMU disk image for installer testing; never use `disk.img` or a
  disk containing user data.
- Installation is not transactional. A write failure or power loss can leave
  the target newly formatted or only partly seeded; there is no automatic
  rollback or recovery. Retry only if you accept another whole-disk format.
- The GUI uses a software framebuffer renderer. Performance depends on the
  framebuffer resolution and QEMU/host display path.
- A successful C translation-unit check does not prove that the complete image
  boots. Always rebuild and test the ISO in QEMU after kernel changes.
