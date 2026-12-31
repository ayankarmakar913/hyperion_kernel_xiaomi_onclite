/*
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
