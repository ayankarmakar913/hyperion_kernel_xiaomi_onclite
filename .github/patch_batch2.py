#!/usr/bin/env python3
"""
Batch 2 backports & enhancements for Hyperion Kernel (Linux 4.9):
  1. Thermal throttling tuning: gently relax early sdm632_gpu_trip0 &
     sdm632_cpu_trip (95000 -> 98000 mC); keep 105 C & 125 C shutdown trips untouched.
  2. Custom I/O scheduler: ZEN (block/zen-iosched.c, FCFS deadline-based,
     sync-biased for flash/UFS/eMMC responsiveness). Keeps cfq as default.
  3. Toggleable / Dynamic Fsync (fs/sync.c): default ENABLED (safe) on boot.
     Exposed at:
       - /sys/module/sync/parameters/fsync_enabled (0/1)
       - /sys/kernel/dyn_fsync/Dyn_fsync_active (0/1)
  4. State Notifier (drivers/misc/state_notifier.c + include/linux/state_notifier.h)
     hooked into drivers/video/fbdev/msm/mdss_fb.c (mdss_fb_blank_sub).
"""

from __future__ import annotations

import argparse
import re
from pathlib import Path

STATE_NOTIFIER_H = r"""#ifndef _LINUX_STATE_NOTIFIER_H
#define _LINUX_STATE_NOTIFIER_H

#include <linux/notifier.h>

#define STATE_NOTIFIER_SUSPEND		0x01
#define STATE_NOTIFIER_ACTIVE		0x02

extern bool state_suspended;

extern int state_register_client(struct notifier_block *nb);
extern int state_unregister_client(struct notifier_block *nb);
extern int state_notifier_call_chain(unsigned long val, void *v);
extern void state_suspend(void);
extern void state_resume(void);

#endif /* _LINUX_STATE_NOTIFIER_H */
"""

STATE_NOTIFIER_C = r"""/*
 * State Notifier driver - lightweight screen on/off notification framework.
 * Adapted for Hyperion Kernel (Linux 4.9).
 */

#include <linux/export.h>
#include <linux/module.h>
#include <linux/notifier.h>
#include <linux/state_notifier.h>

static bool enabled = true;
module_param_named(enabled, enabled, bool, 0664);

bool state_suspended;
EXPORT_SYMBOL(state_suspended);

static BLOCKING_NOTIFIER_HEAD(state_notifier_list);

int state_register_client(struct notifier_block *nb)
{
	return blocking_notifier_chain_register(&state_notifier_list, nb);
}
EXPORT_SYMBOL(state_register_client);

int state_unregister_client(struct notifier_block *nb)
{
	return blocking_notifier_chain_unregister(&state_notifier_list, nb);
}
EXPORT_SYMBOL(state_unregister_client);

int state_notifier_call_chain(unsigned long val, void *v)
{
	return blocking_notifier_call_chain(&state_notifier_list, val, v);
}
EXPORT_SYMBOL_GPL(state_notifier_call_chain);

void state_suspend(void)
{
	if (!enabled || state_suspended)
		return;
	state_suspended = true;
	state_notifier_call_chain(STATE_NOTIFIER_SUSPEND, NULL);
}
EXPORT_SYMBOL_GPL(state_suspend);

void state_resume(void)
{
	if (!enabled || !state_suspended)
		return;
	state_suspended = false;
	state_notifier_call_chain(STATE_NOTIFIER_ACTIVE, NULL);
}
EXPORT_SYMBOL_GPL(state_resume);

static int __init state_notifier_init(void)
{
	pr_info("state_notifier: initialized\n");
	return 0;
}
subsys_initcall(state_notifier_init);
"""

ZEN_IOSCHED_C = r"""/*
 * Zen IO Scheduler (Linux 4.9 port)
 * Simple FCFS deadline-based scheduler with sync/async expiration bias.
 */
#include <linux/blkdev.h>
#include <linux/elevator.h>
#include <linux/bio.h>
#include <linux/module.h>
#include <linux/init.h>
#include <linux/slab.h>

enum zen_data_dir { ASYNC, SYNC };

static const int sync_expire  = HZ / 4;   /* 250 ms */
static const int async_expire = HZ * 2;   /* 2000 ms */
static const int fifo_batch   = 16;

struct zen_data {
	struct list_head fifo_list[2];
	unsigned int batching;
	unsigned int starved;
	int fifo_expire[2];
	int fifo_batch;
	int async_starved;
};

static inline struct zen_data *zen_get_data(struct request_queue *q)
{
	return q->elevator->elevator_data;
}

static void zen_merged_requests(struct request_queue *q, struct request *rq,
				struct request *next)
{
	if (!list_empty(&rq->queuelist) && !list_empty(&next->queuelist)) {
		if (time_before((unsigned long)next->fifo_time,
				(unsigned long)rq->fifo_time)) {
			list_move(&rq->queuelist, &next->queuelist);
			rq->fifo_time = next->fifo_time;
		}
	}
	rq_fifo_clear(next);
}

static void zen_add_request(struct request_queue *q, struct request *rq)
{
	struct zen_data *zdata = zen_get_data(q);
	const int sync = rq_is_sync(rq);

	rq->fifo_time = jiffies + zdata->fifo_expire[sync];
	list_add_tail(&rq->queuelist, &zdata->fifo_list[sync]);
}

static struct request *zen_check_fifo(struct zen_data *zdata, int sync)
{
	if (list_empty(&zdata->fifo_list[sync]))
		return NULL;
	return rq_entry_fifo(zdata->fifo_list[sync].next);
}

static int zen_dispatch_requests(struct request_queue *q, int force)
{
	struct zen_data *zdata = zen_get_data(q);
	struct request *rq = NULL;
	int data_dir = SYNC;

	if (list_empty(&zdata->fifo_list[SYNC]) &&
	    list_empty(&zdata->fifo_list[ASYNC]))
		return 0;

	if (zdata->batching >= zdata->fifo_batch)
		zdata->batching = 0;

	rq = zen_check_fifo(zdata, SYNC);
	if (rq) {
		if (!list_empty(&zdata->fifo_list[ASYNC]) &&
		    zdata->starved >= zdata->async_starved) {
			data_dir = ASYNC;
			zdata->starved = 0;
		} else {
			data_dir = SYNC;
			zdata->starved++;
		}
	} else {
		data_dir = ASYNC;
		zdata->starved = 0;
	}

	rq = zen_check_fifo(zdata, data_dir);
	if (!rq)
		rq = zen_check_fifo(zdata, !data_dir);
	if (!rq)
		return 0;

	rq_fifo_clear(rq);
	zdata->batching++;
	elv_dispatch_sort(q, rq);
	return 1;
}

static struct request *zen_former_request(struct request_queue *q,
					  struct request *rq)
{
	struct zen_data *zdata = zen_get_data(q);
	const int sync = rq_is_sync(rq);

	if (rq->queuelist.prev == &zdata->fifo_list[sync])
		return NULL;
	return list_entry(rq->queuelist.prev, struct request, queuelist);
}

static struct request *zen_latter_request(struct request_queue *q,
					  struct request *rq)
{
	struct zen_data *zdata = zen_get_data(q);
	const int sync = rq_is_sync(rq);

	if (rq->queuelist.next == &zdata->fifo_list[sync])
		return NULL;
	return list_entry(rq->queuelist.next, struct request, queuelist);
}

static int zen_init_queue(struct request_queue *q, struct elevator_type *e)
{
	struct zen_data *zdata;
	struct elevator_queue *eq;

	eq = elevator_alloc(q, e);
	if (!eq)
		return -ENOMEM;

	zdata = kmalloc_node(sizeof(*zdata), GFP_KERNEL, q->node);
	if (!zdata) {
		kobject_put(&eq->kobj);
		return -ENOMEM;
	}
	eq->elevator_data = zdata;

	INIT_LIST_HEAD(&zdata->fifo_list[SYNC]);
	INIT_LIST_HEAD(&zdata->fifo_list[ASYNC]);
	zdata->batching = 0;
	zdata->starved = 0;
	zdata->fifo_expire[SYNC] = sync_expire;
	zdata->fifo_expire[ASYNC] = async_expire;
	zdata->fifo_batch = fifo_batch;
	zdata->async_starved = 4;

	spin_lock_irq(q->queue_lock);
	q->elevator = eq;
	spin_unlock_irq(q->queue_lock);
	return 0;
}

static void zen_exit_queue(struct elevator_queue *e)
{
	struct zen_data *zdata = e->elevator_data;

	BUG_ON(!list_empty(&zdata->fifo_list[SYNC]));
	BUG_ON(!list_empty(&zdata->fifo_list[ASYNC]));
	kfree(zdata);
}

static ssize_t zen_var_show(int var, char *page)
{
	return sprintf(page, "%d\n", var);
}

static ssize_t zen_var_store(int *var, const char *page, size_t count)
{
	unsigned long val;
	int err = kstrtoul(page, 10, &val);

	if (err)
		return err;
	*var = (int)val;
	return count;
}

#define SHOW_FUNC(__NAME, __VAR, __CONV)				\
static ssize_t zen_##__NAME##_show(struct elevator_queue *e, char *page)\
{									\
	struct zen_data *zdata = e->elevator_data;			\
	int __data = __VAR;						\
	if (__CONV)							\
		__data = jiffies_to_msecs(__data);			\
	return zen_var_show(__data, page);				\
}
SHOW_FUNC(sync_expire, zdata->fifo_expire[SYNC], 1);
SHOW_FUNC(async_expire, zdata->fifo_expire[ASYNC], 1);
SHOW_FUNC(fifo_batch, zdata->fifo_batch, 0);
SHOW_FUNC(async_starved, zdata->async_starved, 0);
#undef SHOW_FUNC

#define STORE_FUNC(__NAME, __PTR, MIN, MAX, __CONV)			\
static ssize_t zen_##__NAME##_store(struct elevator_queue *e,		\
				    const char *page, size_t count)	\
{									\
	struct zen_data *zdata = e->elevator_data;			\
	int __data;							\
	int ret = zen_var_store(&__data, page, count);			\
	if (ret < 0)							\
		return ret;						\
	if (__data < (MIN))						\
		__data = (MIN);						\
	else if (__data > (MAX))					\
		__data = (MAX);						\
	*(__PTR) = __CONV ? msecs_to_jiffies(__data) : __data;		\
	return ret;							\
}
STORE_FUNC(sync_expire, &zdata->fifo_expire[SYNC], 0, INT_MAX, 1);
STORE_FUNC(async_expire, &zdata->fifo_expire[ASYNC], 0, INT_MAX, 1);
STORE_FUNC(fifo_batch, &zdata->fifo_batch, 1, 64, 0);
STORE_FUNC(async_starved, &zdata->async_starved, 1, 32, 0);
#undef STORE_FUNC

#define ZEN_ATTR(name) \
	__ATTR(name, S_IRUGO | S_IWUSR, zen_##name##_show, zen_##name##_store)

static struct elv_fs_entry zen_attrs[] = {
	ZEN_ATTR(sync_expire),
	ZEN_ATTR(async_expire),
	ZEN_ATTR(fifo_batch),
	ZEN_ATTR(async_starved),
	__ATTR_NULL
};

static struct elevator_type iosched_zen = {
	.ops = {
		.elevator_merge_req_fn    = zen_merged_requests,
		.elevator_dispatch_fn     = zen_dispatch_requests,
		.elevator_add_req_fn      = zen_add_request,
		.elevator_former_req_fn   = zen_former_request,
		.elevator_latter_req_fn   = zen_latter_request,
		.elevator_init_fn         = zen_init_queue,
		.elevator_exit_fn         = zen_exit_queue,
	},
	.elevator_attrs = zen_attrs,
	.elevator_name  = "zen",
	.elevator_owner = THIS_MODULE,
};

static int __init zen_init(void)
{
	return elv_register(&iosched_zen);
}

static void __exit zen_exit(void)
{
	elv_unregister(&iosched_zen);
}

module_init(zen_init);
module_exit(zen_exit);

MODULE_AUTHOR("Hyperion Kernel");
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Zen IO Scheduler (Linux 4.9)");
"""

DYN_FSYNC_BLOCK = r"""/* Hyperion toggleable / dynamic fsync (default enabled = safe) */
#include <linux/kobject.h>
#include <linux/moduleparam.h>
bool fsync_enabled = true;
module_param_named(fsync_enabled, fsync_enabled, bool, 0664);

static ssize_t dyn_fsync_active_show(struct kobject *kobj,
				     struct kobj_attribute *attr, char *buf)
{
	return sprintf(buf, "%u\n", fsync_enabled ? 1 : 0);
}

static ssize_t dyn_fsync_active_store(struct kobject *kobj,
				      struct kobj_attribute *attr,
				      const char *buf, size_t count)
{
	unsigned int val;

	if (kstrtouint(buf, 10, &val))
		return -EINVAL;
	fsync_enabled = !!val;
	return count;
}

static struct kobj_attribute dyn_fsync_active_attr =
	__ATTR(Dyn_fsync_active, 0664, dyn_fsync_active_show,
	       dyn_fsync_active_store);

static struct attribute *dyn_fsync_attrs[] = {
	&dyn_fsync_active_attr.attr,
	NULL,
};

static struct attribute_group dyn_fsync_attr_group = {
	.attrs = dyn_fsync_attrs,
};

static struct kobject *dyn_fsync_kobj;

static int __init dyn_fsync_init(void)
{
	int ret;

	dyn_fsync_kobj = kobject_create_and_add("dyn_fsync", kernel_kobj);
	if (!dyn_fsync_kobj)
		return -ENOMEM;
	ret = sysfs_create_group(dyn_fsync_kobj, &dyn_fsync_attr_group);
	if (ret)
		kobject_put(dyn_fsync_kobj);
	pr_info("dyn_fsync: initialized (fsync_enabled=%d)\n", fsync_enabled);
	return ret;
}
late_initcall(dyn_fsync_init);
/* End dynamic fsync */
"""


def patch_thermal(root: Path) -> list[str]:
    msgs: list[str] = []
    p = root / "arch/arm64/boot/dts/qcom/sdm632.dtsi"
    s = p.read_text(encoding="utf-8")
    changed = False
    for label in ("sdm632_gpu_trip0: gpu-trip0", "sdm632_cpu_trip:cpu-trip"):
        pat = re.compile(rf"({re.escape(label)}\s*\{{[^}}]*?temperature\s*=\s*<)95000(>;)", re.DOTALL)
        ns, n = pat.subn(r"\g<1>98000\g<2>", s, count=1)
        if n:
            s = ns
            changed = True
            msgs.append(f"[batch2] sdm632.dtsi: {label} 95000 -> 98000 mC")
    if changed:
        p.write_text(s, encoding="utf-8")
    else:
        msgs.append("[batch2] sdm632.dtsi: thermal trips already tuned or not found")
    return msgs


def patch_zen_iosched(root: Path) -> list[str]:
    msgs: list[str] = []
    zen_c = root / "block/zen-iosched.c"
    if not zen_c.exists():
        zen_c.write_text(ZEN_IOSCHED_C, encoding="utf-8")
        msgs.append("[batch2] Created block/zen-iosched.c")

    mk = root / "block/Makefile"
    mk_s = mk.read_text(encoding="utf-8")
    if "zen-iosched.o" not in mk_s:
        mk_s += "\nobj-$(CONFIG_IOSCHED_ZEN)\t+= zen-iosched.o\n"
        mk.write_text(mk_s, encoding="utf-8")
        msgs.append("[batch2] Added zen-iosched.o to block/Makefile")

    kc = root / "block/Kconfig.iosched"
    kc_s = kc.read_text(encoding="utf-8")
    if "config IOSCHED_ZEN" not in kc_s:
        entry = (
            '\nconfig IOSCHED_ZEN\n'
            '\ttristate "Zen I/O scheduler"\n'
            '\tdefault y\n'
            '\t---help---\n'
            '\t  Simple FCFS deadline-based I/O scheduler with sync bias.\n'
        )
        anchor = "config CFQ_GROUP_IOSCHED"
        if anchor in kc_s:
            kc_s = kc_s.replace(anchor, entry + "\n" + anchor, 1)
        else:
            kc_s += entry
        kc.write_text(kc_s, encoding="utf-8")
        msgs.append("[batch2] Added CONFIG_IOSCHED_ZEN to block/Kconfig.iosched")
    return msgs


def patch_dyn_fsync(root: Path) -> list[str]:
    msgs: list[str] = []
    p = root / "fs/sync.c"
    s = p.read_text(encoding="utf-8")
    if "dyn_fsync_active_show" in s:
        return ["[batch2] fs/sync.c: dynamic fsync already present"]

    anchor = "int vfs_fsync_range(struct file *file, loff_t start, loff_t end, int datasync)\n{"
    if anchor not in s:
        raise RuntimeError("vfs_fsync_range anchor not found in fs/sync.c")
    rep = (
        DYN_FSYNC_BLOCK
        + "\n"
        + anchor
        + "\n\tif (!fsync_enabled)\n\t\treturn 0;\n"
    )
    s = s.replace(anchor, rep, 1)
    p.write_text(s, encoding="utf-8")
    msgs.append("[batch2] fs/sync.c: added toggleable/dynamic fsync (default enabled)")
    return msgs


def patch_state_notifier(root: Path) -> list[str]:
    msgs: list[str] = []
    hdr = root / "include/linux/state_notifier.h"
    if not hdr.exists():
        hdr.write_text(STATE_NOTIFIER_H, encoding="utf-8")
        msgs.append("[batch2] Created include/linux/state_notifier.h")

    src = root / "drivers/misc/state_notifier.c"
    if not src.exists():
        src.write_text(STATE_NOTIFIER_C, encoding="utf-8")
        msgs.append("[batch2] Created drivers/misc/state_notifier.c")

    mk = root / "drivers/misc/Makefile"
    mk_s = mk.read_text(encoding="utf-8")
    if "state_notifier.o" not in mk_s:
        mk_s += "\nobj-$(CONFIG_STATE_NOTIFIER)\t+= state_notifier.o\n"
        mk.write_text(mk_s, encoding="utf-8")
        msgs.append("[batch2] Added state_notifier.o to drivers/misc/Makefile")

    kc = root / "drivers/misc/Kconfig"
    kc_s = kc.read_text(encoding="utf-8")
    if "config STATE_NOTIFIER" not in kc_s:
        entry = (
            '\nconfig STATE_NOTIFIER\n'
            '\tbool "State Notifier"\n'
            '\tdefault y\n'
            '\thelp\n'
            '\t  Lightweight screen on/off notification framework.\n'
        )
        kc_s = kc_s.replace("\nendmenu", entry + "\nendmenu", 1)
        if "config STATE_NOTIFIER" not in kc_s:
            kc_s += entry
        kc.write_text(kc_s, encoding="utf-8")
        msgs.append("[batch2] Added CONFIG_STATE_NOTIFIER to drivers/misc/Kconfig")

    fb = root / "drivers/video/fbdev/msm/mdss_fb.c"
    fb_s = fb.read_text(encoding="utf-8")
    if "state_notifier.h" not in fb_s:
        fb_s = "#include <linux/state_notifier.h>\n" + fb_s
        unblank_anchor = "\tcase FB_BLANK_UNBLANK:\n\t\tpr_debug(\"unblank called. cur pwr state=%d\\n\", cur_power_state);\n\t\tret = mdss_fb_blank_unblank(mfd);"
        unblank_rep = (
            unblank_anchor
            + "\n#ifdef CONFIG_STATE_NOTIFIER\n\t\tif (!ret && !mfd->index)\n\t\t\tstate_resume();\n#endif"
        )
        if unblank_anchor not in fb_s:
            raise RuntimeError("FB_BLANK_UNBLANK anchor not found in mdss_fb.c")
        fb_s = fb_s.replace(unblank_anchor, unblank_rep, 1)

        blank_anchor = "case FB_BLANK_POWERDOWN:"
        if blank_anchor in fb_s:
            # Find the mdss_fb_blank_blank call inside that switch case
            pat = re.compile(
                r"(case FB_BLANK_POWERDOWN:.*?ret\s*=\s*mdss_fb_blank_blank\([^;]+;)",
                re.DOTALL,
            )
            fb_s, n = pat.subn(
                r"\1\n#ifdef CONFIG_STATE_NOTIFIER\n\t\tif (!ret && !mfd->index)\n\t\t\tstate_suspend();\n#endif",
                fb_s,
                count=1,
            )
            if not n:
                msgs.append("[batch2] WARNING: FB_BLANK_POWERDOWN call not matched cleanly")
        fb.write_text(fb_s, encoding="utf-8")
        msgs.append("[batch2] Hooked state_notifier into mdss_fb.c")
    return msgs


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("kernel", type=Path)
    args = ap.parse_args()
    root = args.kernel.resolve()

    for fn in (patch_thermal, patch_zen_iosched, patch_dyn_fsync, patch_state_notifier):
        for m in fn(root):
            print(m)


if __name__ == "__main__":
    main()
