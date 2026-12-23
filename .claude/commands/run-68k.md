---
description: Build the 68k version and start it in the QemuMac Quadra 800 VM (Mac OS 7.6.1).
---

Build FuseBots for 68k, put it on QemuMac's shared disk and boot the emulated Quadra 800.

It needs a [QemuMac](https://github.com/matthewdeaves/QemuMac) checkout with Mac OS already installed in
the `68k_quadra_800` VM, and hfsutils (`hmount`, `hcopy`) on the path; the Retro68 toolchain's `bin`
folder has them. Set `QEMUMAC_DIR` to the checkout; the default is `../QemuMac`. If the VM's disk image or
the shared disk is missing, say so and stop: both are made inside QemuMac (see its README).

1. Build. If it fails, show the end of `dist/68k/make.log` and stop.

   ```bash
   tools/build-classic.sh 68k
   ```

2. Copy it to the shared disk. No VM may have the disk open: writing to it then corrupts it.
   If the check below finds one, ask the user to shut it down. `hcopy -m` keeps the resource fork.

   ```bash
   disk="${QEMUMAC_DIR:-../QemuMac}/shared/shared-disk.img"
   lsof "$disk" && { echo "a VM has the shared disk open"; exit 1; }
   hmount "$disk"
   hdel :FuseBots 2>/dev/null
   hcopy -m dist/68k/FuseBots.bin :FuseBots
   humount
   ```

3. Start the VM in the background.

   ```bash
   cd "${QEMUMAC_DIR:-../QemuMac}" && ./run-mac.sh -c vms/68k_quadra_800/68k_quadra_800.conf
   ```

4. Tell the user it is booting and that FuseBots is on the shared disk on the Mac's desktop.

One VM only, so no network match: test those with `make -C tests check` (simulated machines) or real Macs.
