# VirtualBox and VMware

`build.sh` produces `build/caspianos.iso` with both Limine BIOS and UEFI boot
entries. The ISO can be attached directly to a VirtualBox or VMware virtual
machine; no host privileges or disk conversion are required.

## VirtualBox

Create a new **Other/Unknown 64-bit** VM with at least 512 MiB of RAM, attach
`build/caspianos.iso` as its optical disk, and boot from the optical drive. The
default BIOS firmware is supported. UEFI also works when **Enable EFI** is
selected in the VM's System settings.

The equivalent `VBoxManage` setup is:

```sh
VBoxManage createvm --name CaspianOS --register --ostype Other_64
VBoxManage modifyvm CaspianOS --memory 512 --boot1 dvd --boot2 disk
VBoxManage storagectl CaspianOS --name IDE --add ide
VBoxManage storageattach CaspianOS --storagectl IDE --port 1 --device 0 \
  --type dvddrive --medium "$PWD/build/caspianos.iso"
VBoxManage startvm CaspianOS
```

For filesystem testing, add a separate disposable virtual hard disk as the
primary IDE disk. The Setup/Installer formats the complete primary disk as
CaspianFS, so never attach a disk containing data you need.

## VMware Workstation/Fusion

Create a new VM using **Other 64-bit** (or **Other Linux 64-bit**), choose a
single virtual CPU and at least 512 MiB of RAM, and select **Use an existing
virtual disk later**. In the VM's CD/DVD device, choose
`build/caspianos.iso` and enable **Connect at power on**. Start with BIOS
firmware; select EFI in the VM firmware settings if you want to test the UEFI
entry.

VMware's default virtual hardware is compatible with CaspianOS's current
legacy ATA and PS/2 drivers. A separate disposable IDE disk can be attached for
installer and CaspianFS tests. The live ISO remains the boot medium after
installation because the current installer does not install Limine onto the
target disk.

## Rebuild

From the repository root:

```sh
./tools/check-c-sources.sh
./build.sh
```

The resulting `build/caspianos.iso` is the VM boot artifact. `./run.sh` is the
QEMU equivalent and creates a persistent `disk.img` only when one does not
already exist.
