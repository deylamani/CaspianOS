# CaspianFS host utility

`caspfs.py` is a standard-library Python utility for CaspianFS v1 raw disk images.
It does not mount a macOS filesystem driver; it reads/writes the image format directly.

From the CaspianOS project directory:

```sh
python3 tools/caspfs.py info disk.img
python3 tools/caspfs.py ls disk.img
python3 tools/caspfs.py extract disk.img hello.txt ./hello.txt
python3 tools/caspfs.py put disk.img ./notes.txt
python3 tools/caspfs.py rename disk.img old.txt new.txt
python3 tools/caspfs.py delete disk.img old.txt
```

Writes create a numbered `.bak` backup before changing the image. `extract` refuses
to overwrite a host file unless `--force` is supplied. The utility validates the
superblock, directory metadata, filename rules, file extents, and overlapping extents.
Do not access `disk.img` from QEMU while running a host-side write command.

QEMU's `run.sh` now exposes a virtual Intel E1000 Ethernet adapter with user-mode NAT.
This shares the Mac's network connection (including Wi-Fi) with the guest as Ethernet.
CaspianOS still needs an E1000 driver, DHCP, ARP, IPv4, and ICMP before guest-side
network tools such as `ping` can work.
