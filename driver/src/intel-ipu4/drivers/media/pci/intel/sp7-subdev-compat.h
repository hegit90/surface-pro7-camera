/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Linux 7.4 added a client info argument to the set_fmt, get_selection and
 * set_selection pad operations. This driver does not use it, so the functions
 * keep their old form and get a thin wrapper on new kernels.
 */
#ifndef SP7_SUBDEV_COMPAT_H
#define SP7_SUBDEV_COMPAT_H

#include <linux/version.h>
#include <media/v4l2-subdev.h>

#if LINUX_VERSION_CODE >= KERNEL_VERSION(7, 4, 0)
#define SP7_WRAP(fn, type)						\
static int fn##_ci(struct v4l2_subdev *sd,				\
		   const struct v4l2_subdev_client_info *ci,		\
		   struct v4l2_subdev_state *state, struct type *arg)	\
{									\
	return fn(sd, state, arg);					\
}
#define SP7_OP(fn)		fn##_ci
#define SP7_NO_CLIENT		NULL,
#else
#define SP7_WRAP(fn, type)
#define SP7_OP(fn)		fn
#define SP7_NO_CLIENT
#endif

#define SP7_WRAP_FMT(fn)	SP7_WRAP(fn, v4l2_subdev_format)
#define SP7_WRAP_SEL(fn)	SP7_WRAP(fn, v4l2_subdev_selection)

#endif /* SP7_SUBDEV_COMPAT_H */
