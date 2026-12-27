# Surface Pro 7 camera driver for Linux

Front (OV5693) and rear (OV8865) cameras of the Microsoft Surface Pro 7, whose
camera processor (Intel IPU4P, PCI 8086:8a19) has no driver in mainline Linux.

**Status: 0.9.1, beta.** Both cameras work on a real Surface Pro 7 with Arch
Linux. This installs kernel code that no kernel maintainer has reviewed. Read
"What was tested" and [SECURITY.md](SECURITY.md) before you trust it.

Not for the Surface Pro 7+. That one has an IPU6 (8086:9a19); see
linux-surface pull request 2252 instead.

## Upsides and downsides

### Upsides

- **Both cameras work**, front and rear, on hardware that mainline Linux does
  not support.
- **The camera chip is walled off.** The IOMMU limits it to the memory the
  driver gives it. If that protection is off, the driver does not load.
- **Data from the chip is checked** before the kernel uses it.
- **The firmware is verified** against Microsoft's signature, then checked
  again at every boot.
- **The cameras are locked by default**, open for one user at a time, and close
  again by timer.
- **It follows your kernels.** It is built for every installed 7.x kernel,
  surface or normal, and rebuilt by itself after kernel updates (not with Secure
  Boot on, which needs your passphrase).
- **You can undo it** with one command, and check the source yourself:
  `tests/run.sh --upstream` compares it with the original.

### Downsides

- **It is a lot of kernel code that no kernel developer has reviewed.** Only the
  most exposed parts were audited. A bug in the rest could crash the computer
  or be exploited.
- **The new patches were written with an AI model** and tried by one person on
  one Surface. Treat them accordingly.
- **You have to unlock the cameras with sudo** before you use them. When the
  timer runs out, the picture stops, even in a call. Unlocking and locking
  interrupt sound for a second.
- **While unlocked, every program you run can use the cameras.**
- **Not every app works.** Apps need PipeWire support. Those that only know
  `/dev/video*` need a loopback device, which the lock does not control.
- **No infrared camera**, so no face login. The rear camera has fixed focus,
  colours are not calibrated, and only one camera runs at a time.
- **Video can start about 2 seconds late.**
- **It needs `intel_iommu=on`**, which has caused touch problems on some Surface
  kernels. Test touch and pen before you keep it.
- **A new kernel version can break it.** The cameras then stay off until the
  driver is updated.
- **Installing is not light:** about 680 MB to download, a compiler, and on Arch
  one package from the AUR.
- **Not confirmed on a real Surface yet:** the lock right after boot, and
  suspend and resume.

**Use it if** you want the cameras on your own Surface Pro 7 and accept beta
kernel code. **Do not use it** on a computer you cannot afford to have crash, or
on one that belongs to an employer who has not approved it.

## Install

    ./prepare.sh              # run first, as your normal user, without sudo
    sudo reboot               # if it tells you to
    ./sp7cam check            # read-only; fix every FAIL first
    sudo ./sp7cam install     # verified firmware, build, sign, lock
    sudo reboot
    ./sp7cam status
    sudo ./sp7cam unlock      # cameras usable for 60 minutes
    ./sp7cam test             # saves one picture per camera

These steps install programs that run as root and in the kernel. Read
`prepare.sh`, `sp7cam` and `patches/` first; `tests/run.sh --upstream` proves
that the driver source is the upstream source plus those patches.

### What prepare.sh does

It asks before every change. `./prepare.sh --check` only shows what is missing.
Running it again is safe: it skips what is already in place.

1. Stops if this is not a Surface Pro 7.
2. Updates the system (required on Arch, optional elsewhere).
3. Installs the headers of every installed 7.x kernel, not only the running one.
4. Installs the tools. On Arch, osslsigncode comes from the AUR, where anyone
   can publish: the script shows you its build file and asks before building it.
5. Adds `intel_iommu=on` for every kernel, because the Arch surface kernel
   ships with the IOMMU off. It backs up both GRUB files and puts them back if
   anything fails. It edits GRUB, and Fedora's boot entries through grubby. For
   systemd-boot and unified kernel images it tells you what to add.

After that reboot, test touch, pen, Wi-Fi, sound and sleep. If something broke,
press e in the GRUB menu, delete `intel_iommu=on` and press Ctrl+X to boot
without it once. Then remove it from /etc/default/grub and run
`sudo grub-mkconfig -o /boot/grub/grub.cfg`.

### Secure Boot

Do not simply switch Secure Boot on. Unless your boot loader and kernel are
signed with keys the firmware trusts, the computer will not start. On Arch,
signing modules also needs shim, and the kernel only refuses unsigned ones with
`module.sig_enforce=1` or lockdown. Treat it as a separate project. The camera
driver does not depend on it.

With Secure Boot on, install asks for a passphrase (protects the signing key,
keep it) and then a one-time password. On the blue screen at the next boot
choose Enroll MOK > Continue > Yes and type the one-time password.

### More than one kernel, and kernel updates

A driver only fits the exact kernel it was built for. Install builds one for
every installed 7.x kernel that has its headers package: `linux-surface` needs
`linux-surface-headers`, the normal `linux` needs `linux-headers`. Older kernels,
`linux-lts` for example, are skipped if they are not 7.x.

Two things keep it built after updates:

- On Arch, a pacman hook rebuilds for all kernels when one is updated.
- On every distribution, if the kernel you boot has no driver yet, it is built
  during that boot. The cameras come up a few minutes later that one time. The
  headers of that kernel must be installed; run `./prepare.sh` after adding a
  new kernel.

With Secure Boot on, neither can sign the driver without your passphrase, so
run `sudo sp7cam rebuild` after a kernel update.

Touch and pen need the surface kernel. On the normal kernel only the cameras
are covered by this package.

Install puts a root-owned copy in /usr/local/lib/sp7-camera and the command
`sp7cam` in your path, so the folder you unpacked can be deleted afterwards.

Remove everything with `sudo ./sp7cam uninstall`, then reboot.

## Everyday use

    sudo ./sp7cam unlock 30   # open for 30 minutes, for your account only
    sudo ./sp7cam lock        # close now
    sudo ./sp7cam off         # do not load the driver from the next boot
    sudo ./sp7cam on

Unlocking and locking restart PipeWire, so sound stops for a second. Unlock
before you open the app that needs the camera.

## Using the cameras

Apps reach the cameras through PipeWire and libcamera, not /dev/video*.

- GNOME Snapshot works as is.
- Firefox: set media.webrtc.camera.allow-pipewire to true in about:config.
- Chromium, Edge, Brave: start with --enable-features=WebRtcPipeWireCamera
- Apps that only read /dev/video* will not work without a v4l2loopback bridge.

Only one camera can run at a time.

## What was tested, and where

| Test | Where |
|---|---|
| Both cameras, Snapshot, Secure Boot | Upstream author, one Surface Pro 7, kernel 7.3.6-1-surface, WITHOUT patches 0007 and 0008 |
| Build and symbols | Kernels 7.3.6 and 7.4 (mainline) and 7.3.10 with the Surface patches |
| Signing, passphrase, removal of an older install, several kernels at once | A build machine |
| Memory isolation; hostile firmware rewriting shared memory | QEMU with an emulated VT-d and a test PCI device, KASAN, lockdep and DMA-API debugging (tests/iommu-test.c) |
| Hostile queue indices, 3 million rounds | The real queue code under AddressSanitizer (tests/queue-fuzz.c) |
| Signature gate: tampered, unsigned, impostor, wrong company, expired | A build machine with test files |
| Both cameras, isolation, firmware pin | Surface Pro 7, Arch, kernel 7.3.10-arch1-1-surface, before patch 0010 |
| prepare.sh: several kernels, nothing installed, failed GRUB update, second run, wrong computer | A simulated Arch system with stand-in package tools; NOT run on a real one yet |
| Build at boot for a kernel without a driver | The build command, for 7.3.10 and 7.4, on a build machine; NOT during a real boot |
| Camera lock and unlock commands | The same Surface, and fake device nodes |
| Cameras start up locked (patch 0010) | A real udev in QEMU, with stand-in devices |
| Buffer and format checks, firmware file checks, stream number check | Reviewed and compiled only; they need the real chip to run |
| Patch 0010 on a real Surface, suspend and resume, Debian, Fedora | NOT tested |

## Known limits

- The infrared camera is off: it does not stream reliably with this stack.
- Fixed focus on the rear camera. Low-resolution binned sensor modes are hidden.
- A start sometimes stalls on a corrupt first frame. The driver restarts it, so
  video can appear about 2 seconds late.
- Suspend and resume: not tested by the upstream author.

## Security

Against the camera chip and its firmware:

- IOMMU isolation is on. The chip reaches only the pages mapped for it.
- What the firmware says is not trusted. Queue descriptors, queue indices,
  stream numbers and buffer handles are checked, so it cannot trick the kernel
  into reading or writing memory on its behalf.
- The firmware package must carry a valid, unrevoked Microsoft signature that
  chains to Microsoft's 2010 or 2011 root (certs/). The extracted file is pinned
  and checked at every boot. If any of this fails, nothing loads.

Against programs on your computer:

- Cameras are locked: only root can open them until `sudo ./sp7cam unlock`,
  which opens them for one user and closes them again by timer.
- The image size cannot be changed under buffers that already exist (the camera
  could write past their end), user-pointer buffers are refused, and the raw
  firmware command device and the debug files are not created.

Against tampering:

- With Secure Boot and signature enforcement, modules are signed by a key that is stored encrypted under
  your passphrase and is valid for kernel modules only, not boot loaders.

What remains, honestly:

- The driver is still large out-of-tree kernel code. Two message paths, the
  buffer path and the firmware file parser were audited line by line; not all of
  it was, and nobody at kernel.org has reviewed it.
- While unlocked, any program running as you can use the camera. The light next
  to the lens is the thing to trust.
- Root can undo all of this, and with Secure Boot off can load any module.
- The firmware learns some kernel addresses. The original protocol needs that.

If the cameras do not work, run `./sp7cam status`. IOMMU fault lines there mean
isolation is blocking something. To confirm, `sudo ./sp7cam isolation off`,
reboot, test, then go back with `sudo ./sp7cam isolation strict`.

## Contents and changes

- driver/   paicheck/surfacepro7-camera-ir at commit 92bfe68, patches applied
- patches/  0001-0006 from csrong99/sp7-pro-ipu4-camera at a76e431; 0007
            (isolation), 0008 (input checks), 0009 (Linux 7.4) and 0010
            (lock at boot) are new
- tests/    checks anyone can run, and the kernel modules used above
- certs/    the two Microsoft root certificates, fingerprints as published in
            Microsoft's own CA audit reports
- boot/     boot and desktop files, based on the same project
- sp7cam    new: Arch, Debian/Ubuntu and Fedora support, checks, status, test

Different from upstream: the front camera is not mirrored by default (edit
mirror= in /etc/modprobe.d/sp7-camera.conf), missing kernel symbols stop the
install, and desktop files are installed system-wide.

## Credits and licence

GPL-2.0, see [LICENSE](LICENSE). This project stands on the work of others:

- Intel, for the original IPU4 driver
- [ruslanbay/ipu4-next](https://github.com/ruslanbay/ipu4-next)
- [georgemihaila/sp7-ipu4-camera](https://github.com/georgemihaila/sp7-ipu4-camera)
- [paicheck/surfacepro7-camera-ir](https://github.com/paicheck/surfacepro7-camera-ir), the driver in `driver/`
- [csrong99/sp7-pro-ipu4-camera](https://github.com/csrong99/sp7-pro-ipu4-camera), patches 0001 to 0006 and the boot files

Patches 0007 to 0010, `sp7cam` and the tests were written with the help of
Claude, an AI model by Anthropic, and tried on hardware by the maintainer.

The camera firmware is Microsoft's. It is not included; `sp7cam install`
downloads it from Microsoft. Not affiliated with Microsoft or Intel.
