#pragma once

#include <cpuinfo.h>
#include <cpuinfo/common.h>

/**
 * Definition of a LoongArch Linux processor. It is composed of the base
 * processor definition in "include/cpuinfo.h" and flags specific to LoongArch
 * Linux implementations.
 */
struct cpuinfo_loongarch_linux_processor {
	/* Public ABI cpuinfo structures. */
	struct cpuinfo_processor processor;
	struct cpuinfo_core core;
	struct cpuinfo_cluster cluster;
	struct cpuinfo_package package;

	/**
	 * Linux-specific flags for the logical processor:
	 * - Bit field that can be masked with CPUINFO_LINUX_FLAG_*.
	 */
	uint32_t flags;

	/**
	 * Minimum processor ID on the cluster which includes this logical
	 * processor. This value can serve as an ID for the cluster of logical
	 * processors: it is the same for all logical processors on the same
	 * cluster.
	 */
	uint32_t cluster_leader_id;

	/**
	 * Minimum processor ID on the core which includes this logical
	 * processor. This value can serve as an ID for the core of logical
	 * processors: it is the same for all logical processors on the same
	 * core.
	 */
	uint32_t core_leader_id;

	/**
	 * Minimum processor ID on the package which includes this logical
	 * processor. This value can serve as an ID for the package of logical
	 * processors: it is the same for all logical processors on the same
	 * package.
	 */
	uint32_t package_leader_id;
};

#if CPUINFO_ARCH_LOONGARCH64
/**
 * Reads AT_HWCAP from `getauxval` and populates the cpuinfo_loongarch_isa
 * structure.
 */
CPUINFO_INTERNAL void cpuinfo_loongarch64_linux_decode_isa_from_hwcap(
	struct cpuinfo_loongarch_isa isa[restrict static 1]);

/**
 * Reads PRID via `cpucfg` and determines the processor vendor and
 * micro-architecture.
 */
CPUINFO_INTERNAL void cpuinfo_loongarch64_linux_decode_vendor_uarch_from_cpucfg(
	const struct cpuinfo_loongarch_isa isa[restrict static 1],
	enum cpuinfo_vendor vendor[restrict static 1],
	enum cpuinfo_uarch uarch[restrict static 1]);
#endif

/**
 * Reads sysfs cache topology for a given CPU and populates cache structures.
 * Returns true if any cache information was found.
 */
CPUINFO_INTERNAL bool cpuinfo_loongarch_linux_parse_cache_from_sysfs(
	uint32_t cpu_id,
	struct cpuinfo_cache l1i[restrict static 1],
	struct cpuinfo_cache l1d[restrict static 1],
	struct cpuinfo_cache l2[restrict static 1],
	struct cpuinfo_cache l3[restrict static 1]);

/**
 * Information about cache sharing topology for a given cache level.
 */
struct cpuinfo_loongarch_cache_sharing_info {
	uint32_t min_cpu;
	uint32_t cpu_count;
};

/**
 * Gets cache sharing information for the cache at the given level.
 * Returns true if the cache level exists for the given CPU.
 */
CPUINFO_INTERNAL bool cpuinfo_loongarch_linux_get_cache_sharing(
	uint32_t cpu_id,
	uint32_t cache_level,
	struct cpuinfo_loongarch_cache_sharing_info sharing[restrict static 1]);

/* Used to determine which uarch is associated with the current thread. */
extern CPUINFO_INTERNAL const uint32_t* cpuinfo_linux_cpu_to_uarch_index_map;
