# Tests

`tests/run.sh` runs without a Surface and is what CI runs. `--upstream` also
proves that `driver/src` is the upstream source plus the files in `patches/`.

The other two are kernel modules for a virtual machine. Never load them on a
computer you use: they write to memory and register fake devices on purpose.

- `iommu-test.c` needs QEMU with `-device intel-iommu,intremap=on` and
  `-device edu,dma_mask=0x7fffffffff`, and a kernel with `intel_iommu=on
  iommu.strict=1`. Build it against the driver's headers, load `intel_ipu4`,
  then load it. It prints `IPUTEST DONE failures=0`.
- `udev-lock-test.c` registers a media and a video device below a PCI device,
  with `rename_parent=1` the way the driver did before patch 0010. With the
  rule from `boot/` installed (adjust the PCI address), both nodes must end up
  `root:root 0600`.
