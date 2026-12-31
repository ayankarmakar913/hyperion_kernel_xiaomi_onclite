#ifndef _LINUX_STATE_NOTIFIER_H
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
