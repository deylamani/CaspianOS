# CaspianOS hardware support (current source tree)

This is an experimental hobby kernel, not a general-purpose PC operating
system yet. The table describes drivers present in this source tree; it does
not imply support for every physical device using the same broad interface.

| Area | Current implementation | Practical scope |
|---|---|---|
| Boot | Limine protocol | x86_64 BIOS/UEFI boot path; kernel clears IF and DF before initialization |
| Display | Limine framebuffer | 32-bit RGB framebuffer; software-rendered desktop |
| PCI | PCI configuration mechanism #1 | Enumerates buses/devices/functions and reports vendor IDs plus class/subclass/programming-interface labels; Wi-Fi, Bluetooth and USB labels are discovery only, not working drivers |
| Storage | Legacy ATA PIO, primary master | QEMU IDE-compatible disk; no AHCI/NVMe driver |
| Keyboard | PS/2 set-1 style scan-code input | Basic US keyboard map; no USB HID driver |
| Mouse | PS/2 auxiliary-port mouse | ACK-checked initialization; IRQ1 is masked while reading the 8042 command byte so the keyboard handler cannot consume it; 3/4-byte packets, movement, left/right click edges, and wheel; no USB HID driver |
| Interrupts | 8259 PIC | Maskable interrupts stay disabled until IDT, PIC, and handlers are initialized; no local APIC/IOAPIC support |
| Timer | PIT channel 0 | Periodic tick source |
| Debug | COM1 serial | Early boot and diagnostic output; bounded polling prevents an unavailable UART from stalling boot |
| Memory | Limine memory map + HHDM, PMM, fixed kernel heap | Basic physical page allocation and kernel allocation |

## Not implemented yet

- ACPI table parsing and standards-based power management
- APIC/IOAPIC and SMP scheduling
- USB xHCI/EHCI/UHCI and USB HID
- SATA AHCI, NVMe, virtio-blk, and general block-device layer
- Ethernet drivers, network stack, Wi-Fi, and Bluetooth
- GPU-specific acceleration, audio, webcam, and laptop hotkeys
- Generic PCI driver binding and a device model
- User mode, process isolation, and system-call ABI

The QEMU launcher should be treated as a compatibility target for the
implemented legacy devices. Adding a virtual device to QEMU does not add its
kernel driver.

The PS/2 mouse is initialized by the desktop and reports `[ OK ] PS/2 mouse on
IRQ12` on the serial console when ready. If initialization times out, the
console reports why and the pointer remains unavailable; USB mice are not
supported until USB host-controller and HID drivers exist.

## Network, USB, Wi-Fi, and Bluetooth boundary

The `pci` inventory can identify standard PCI class codes for Ethernet,
802.11a/b, Bluetooth, and USB host controllers, including USB UHCI, OHCI,
EHCI, and xHCI programming interfaces. This is identification only: the
kernel currently has no PCI BAR/resource mapping or driver binding, DMA-safe
buffer mapping, USB host-controller/enumeration stack, network stack, firmware
loader, Wi-Fi MAC/PHY implementation, or Bluetooth HCI/L2CAP stack. A detected
device does not mean it can transmit, receive, pair, or enumerate peripherals.

The installed QEMU build provides wired NIC models (including e1000, e1000e,
RTL8139, and virtio-net) and USB controllers, but exposes no Wi-Fi or Bluetooth
device model. A QEMU wired NIC would still need a NIC driver and network stack;
it is not a wireless test target. The realistic next networking target is a
polled wired QEMU NIC after PCI resource access and a minimal network stack.
USB peripherals require a working host controller and enumeration before USB
Bluetooth or USB HID can be considered.
