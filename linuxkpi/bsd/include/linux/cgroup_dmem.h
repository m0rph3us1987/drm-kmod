/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _LINUX_CGROUP_DMEM_H
#define _LINUX_CGROUP_DMEM_H

#include <linux/types.h>

/* FreeBSD has no Linux device-memory cgroup controller. */
struct dmem_cgroup_region;
struct dmem_cgroup_pool_state;

static inline struct dmem_cgroup_region *
dmem_cgroup_register_region(u64 size, const char *name, ...)
{
	return NULL;
}

static inline void
dmem_cgroup_unregister_region(struct dmem_cgroup_region *region)
{
}

static inline int
dmem_cgroup_try_charge(struct dmem_cgroup_region *region, u64 size,
    struct dmem_cgroup_pool_state **pool,
    struct dmem_cgroup_pool_state **limit_pool)
{
	*pool = NULL;
	*limit_pool = NULL;
	return 0;
}

static inline void
dmem_cgroup_uncharge(struct dmem_cgroup_pool_state *pool, u64 size)
{
}

static inline void
dmem_cgroup_pool_state_put(struct dmem_cgroup_pool_state *pool)
{
}

static inline bool
dmem_cgroup_state_evict_valuable(struct dmem_cgroup_pool_state *limit,
    struct dmem_cgroup_pool_state *pool, bool try_low, bool *hit_low)
{
	return true;
}

#endif
