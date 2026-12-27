# Changelog

## 0.9.1

- `prepare.sh`: run before installing. Updates the system, installs headers for
  every 7.x kernel, installs the tools, and turns the IOMMU on in GRUB with
  backups. Asks before every change; `--check` only looks.
- The driver is built during boot if the running kernel has none, on every
  distribution.

## 0.9.0

First public version. Not 1.0, because the boot-time lock (patch 0010) and
suspend and resume have not been confirmed on a real Surface.

- Front and rear cameras of the Surface Pro 7 on Linux 7.x, up to 7.4.
- Camera processor isolated by the IOMMU in strict mode (0007).
- Data from the firmware and from apps is checked (0008).
- Linux 7.4 support (0009).
- Cameras start up locked (0010).
- `sp7cam`: check, install, unlock, lock, status, test, rebuild, uninstall.
- Rebuilds for every installed 7.x kernel, automatically on Arch.
