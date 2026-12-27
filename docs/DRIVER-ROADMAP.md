# Driver development roadmap

Recommended order for growing hardware support without destabilizing the current
QEMU target:

1. **Device model and block layer:** define common device interfaces before
   adding multiple storage controllers.
2. **ACPI discovery:** parse RSDP/RSDT/XSDT and MADT; expose power-button and
   shutdown information only after table validation is reliable.
3. **Local APIC/IOAPIC:** replace legacy PIC-only interrupt routing and enable
   safe multi-core interrupt handling before SMP.
4. **virtio-blk:** a practical QEMU storage target with a modern queue model.
5. **e1000 + basic Ethernet:** PCI BAR mapping, DMA-safe buffers, interrupt or
   polling mode, then a separate network stack.
6. **USB xHCI + HID:** controller initialization, transfer rings, enumeration,
   keyboard and mouse HID support.
7. **AHCI / NVMe:** modern SATA and PCIe storage after the block layer exists.
8. **Audio and graphics acceleration:** device-specific drivers after memory
   mapping, DMA, and interrupt infrastructure mature.
9. **Wi-Fi and Bluetooth:** only after PCI resource access, DMA-safe buffers,
   firmware loading, interrupt routing, and their protocol foundations exist.
   Wi-Fi additionally needs a network stack and chipset-specific MAC/PHY
   support; Bluetooth additionally needs USB or a supported PCI transport plus
   HCI and higher-level protocol support. Start with a documented chipset and
   firmware source rather than claiming generic device-class support.

Do not label a device class supported just because PCI enumeration identifies
its vendor/device ID. Enumeration is discovery, not a functional driver.
The current PCI inventory also reports class/subclass/programming-interface
labels for wireless and USB candidates; these labels do not change the support
boundary in `HARDWARE-SUPPORT.md`.
