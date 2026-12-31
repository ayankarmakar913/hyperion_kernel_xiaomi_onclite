/*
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
