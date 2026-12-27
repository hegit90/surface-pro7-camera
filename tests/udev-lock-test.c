// SPDX-License-Identifier: GPL-2.0-only
/* Registers a media + video device under a PCI device, the way ipu.c does. */
#include <linux/module.h>
#include <linux/pci.h>
#include <media/v4l2-device.h>
#include <media/v4l2-dev.h>
#include <media/v4l2-ioctl.h>
#include <media/media-device.h>
static bool rename_parent = true; module_param(rename_parent, bool, 0444);
static struct media_device mdev; static struct v4l2_device v4l2; static struct video_device vdev;
#include <media/v4l2-fh.h>
#include <media/v4l2-ioctl.h>
static const struct v4l2_file_operations fops = { .owner = THIS_MODULE, .open = v4l2_fh_open, .release = v4l2_fh_release, .unlocked_ioctl = video_ioctl2 };
static struct mutex lk; static struct media_pad pad = { .flags = MEDIA_PAD_FL_SINK };
static const struct v4l2_ioctl_ops iops = { };
static struct device child; static void rel(struct device *d) { }
static int __init i(void)
{
	struct pci_dev *p = pci_get_device(0x1234, 0x11e8, NULL); int r;
	if (!p) return -ENODEV;
	if (rename_parent) dev_set_name(&p->dev, "intel-ipu");
	child.parent = &p->dev; child.release = rel; dev_set_name(&child, "intel-ipu60");
	r = device_register(&child); if (r) return r;
	mdev.dev = &child; strscpy(mdev.model, "t", sizeof(mdev.model)); media_device_init(&mdev); r = media_device_register(&mdev); if (r) return r;
	strscpy(v4l2.name, "t", sizeof(v4l2.name)); v4l2.mdev = &mdev; r = v4l2_device_register(&child, &v4l2); if (r) return r;
	strscpy(vdev.name, "Intel IPU4 test", sizeof(vdev.name)); vdev.fops = &fops; vdev.ioctl_ops = &iops; vdev.release = video_device_release_empty; vdev.v4l2_dev = &v4l2; vdev.device_caps = V4L2_CAP_VIDEO_CAPTURE | V4L2_CAP_STREAMING;
	mutex_init(&lk); vdev.lock = &lk; r = media_entity_pads_init(&vdev.entity, 1, &pad); if (r) return r;
	r = video_register_device(&vdev, VFL_TYPE_VIDEO, -1); pr_info("lk: video %d\n", r); return r;
	return video_register_device(&vdev, VFL_TYPE_VIDEO, -1);
}
static void __exit e(void) { }
module_init(i); module_exit(e); MODULE_LICENSE("GPL");
