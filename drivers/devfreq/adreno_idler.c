/*
 * Author: Park Ju Hyung aka arter97 <qkrwngud825@gmail.com>
 * Adreno Idler - drops Adreno GPU frequency to idle faster.
 */

#include <linux/module.h>
#include <linux/devfreq.h>
#include <linux/msm_adreno_devfreq.h>

#define ADRENO_IDLER_MAJOR_VERSION 1
#define ADRENO_IDLER_MINOR_VERSION 1

static unsigned long idleworkload = 5000;
module_param_named(adreno_idler_idleworkload, idleworkload, ulong, 0664);

static unsigned int idlewait = 20;
module_param_named(adreno_idler_idlewait, idlewait, uint, 0664);

static unsigned int downdifferential = 20;
module_param_named(adreno_idler_downdifferential, downdifferential, uint, 0664);

static bool adreno_idler_active = true;
module_param_named(adreno_idler_active, adreno_idler_active, bool, 0664);

static unsigned int idlecount;

int adreno_idler(struct devfreq_dev_status stats, struct devfreq *devfreq,
		 unsigned long *freq)
{
	if (!adreno_idler_active || !devfreq || !devfreq->profile ||
	    !devfreq->profile->freq_table || !devfreq->profile->max_state)
		return 0;

	if (stats.busy_time < idleworkload) {
		idlecount++;
		if (*freq == devfreq->profile->freq_table[devfreq->profile->max_state - 1])
			return 1;
		if (idlecount >= idlewait &&
		    stats.busy_time * 100 < stats.total_time * downdifferential) {
			*freq = devfreq->profile->freq_table[devfreq->profile->max_state - 1];
			idlecount--;
			return 1;
		}
	} else {
		idlecount = 0;
	}

	return 0;
}
EXPORT_SYMBOL(adreno_idler);
