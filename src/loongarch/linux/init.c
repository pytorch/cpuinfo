#include <string.h>

#include <cpuinfo/internal-api.h>
#include <cpuinfo/log.h>
#include <linux/api.h>
#include <loongarch/cpucfg.h>
#include <loongarch/linux/api.h>

/* ISA structure to hold supported extensions. */
struct cpuinfo_loongarch_isa cpuinfo_isa = {0};

/* Helper function to bitmask flags and ensure operator precedence. */
static inline bool bitmask_all(uint32_t flags, uint32_t mask) {
	return (flags & mask) == mask;
}

static int compare_loongarch_linux_processors(const void* a, const void* b) {
	const struct cpuinfo_loongarch_linux_processor* pa = (const struct cpuinfo_loongarch_linux_processor*)a;
	const struct cpuinfo_loongarch_linux_processor* pb = (const struct cpuinfo_loongarch_linux_processor*)b;
	if (pa->core.uarch != pb->core.uarch) {
		return (pa->core.uarch < pb->core.uarch) ? -1 : 1;
	}
	if (pa->processor.linux_id != pb->processor.linux_id) {
		return (pa->processor.linux_id < pb->processor.linux_id) ? -1 : 1;
	}
	return 0;
}

/**
 * Parses the core cpus list for each processor. This function is called once
 * per-processor, with the IDs of all other processors in the core list.
 *
 * The 'processor_[start|count]' are populated in the processor's 'core'
 * attribute, with 'start' being the smallest ID in the core list.
 *
 * The 'core_leader_id' of each processor is set to the smallest ID in it's
 * core CPU list.
 *
 * Precondition: The element in the 'processors' list must be initialized with
 * their 'core_leader_id' to their index in the list.

 * E.g. processors[0].core_leader_id = 0.
 */
static bool core_cpus_parser(
	uint32_t processor,
	uint32_t core_cpus_start,
	uint32_t core_cpus_end,
	struct cpuinfo_loongarch_linux_processor* processors) {
	uint32_t processor_start = UINT32_MAX;
	uint32_t processor_count = 0;

	/* If the processor already has a leader, use it. */
	if (bitmask_all(processors[processor].flags, CPUINFO_LINUX_FLAG_CORE_CLUSTER)) {
		processor_start = processors[processor].core_leader_id;
	}

	for (size_t core_cpu = core_cpus_start; core_cpu < core_cpus_end; core_cpu++) {
		if (!bitmask_all(processors[core_cpu].flags, CPUINFO_LINUX_FLAG_VALID)) {
			continue;
		}
		/**
		 * The first valid processor observed is the smallest ID in the
		 * list that attaches to this core.
		 */
		if (processor_start == UINT32_MAX) {
			processor_start = core_cpu;
		}
		processors[core_cpu].core_leader_id = processor_start;
		processors[core_cpu].processor.smt_id = processors[processor].core.processor_count + processor_count;
		processor_count++;
	}
	/**
	 * If the cluster flag has not been set, assign the processor start. If
	 * it has been set, only apply the processor start if it's less than the
	 * held value. This can happen if the callback is invoked twice:
	 *
	 * e.g. core_cpu_list=1,10-12
	 */
	if (!bitmask_all(processors[processor].flags, CPUINFO_LINUX_FLAG_CORE_CLUSTER) ||
	    processors[processor].core.processor_start > processor_start) {
		processors[processor].core.processor_start = processor_start;
		processors[processor].core_leader_id = processor_start;
	}
	processors[processor].core.processor_count += processor_count;
	processors[processor].flags |= CPUINFO_LINUX_FLAG_CORE_CLUSTER;
	/* The parser has failed only if no processors were found. */
	return processor_count != 0;
}

/**
 * Parses the cluster cpu list for each processor. This function is called once
 * per-processor, with the IDs of all other processors in the cluster.
 *
 * The 'cluster_leader_id' of each processor is set to the smallest ID in it's
 * cluster CPU list.
 *
 * Precondition: The element in the 'processors' list must be initialized with
 * their 'cluster_leader_id' to their index in the list.
 * E.g. processors[0].cluster_leader_id = 0.
 */
static bool cluster_cpus_parser(
	uint32_t processor,
	uint32_t cluster_cpus_start,
	uint32_t cluster_cpus_end,
	struct cpuinfo_loongarch_linux_processor* processors) {
	uint32_t processor_start = UINT32_MAX;
	uint32_t processor_count = 0;

	/* If the processor already has a leader, use it. */
	if (bitmask_all(processors[processor].flags, CPUINFO_LINUX_FLAG_CLUSTER_CLUSTER)) {
		processor_start = processors[processor].cluster_leader_id;
	}

	for (size_t cluster_cpu = cluster_cpus_start; cluster_cpu < cluster_cpus_end; cluster_cpu++) {
		if (!bitmask_all(processors[cluster_cpu].flags, CPUINFO_LINUX_FLAG_VALID)) {
			continue;
		}
		/**
		 * The first valid processor observed is the smallest ID in the
		 * list that attaches to this cluster.
		 */
		if (processor_start == UINT32_MAX) {
			processor_start = cluster_cpu;
		}
		processors[cluster_cpu].cluster_leader_id = processor_start;
		processor_count++;
	}
	/**
	 * If the cluster flag has not been set, assign the processor start. If
	 * it has been set, only apply the processor start if it's less than the
	 * held value. This can happen if the callback is invoked twice:
	 *
	 * e.g. cluster_cpus_list=1,10-12
	 */
	if (!bitmask_all(processors[processor].flags, CPUINFO_LINUX_FLAG_CLUSTER_CLUSTER) ||
	    processors[processor].cluster.processor_start > processor_start) {
		processors[processor].cluster.processor_start = processor_start;
		processors[processor].cluster_leader_id = processor_start;
	}
	processors[processor].cluster.processor_count += processor_count;
	processors[processor].flags |= CPUINFO_LINUX_FLAG_CLUSTER_CLUSTER;
	return true;
}

/**
 * Parses the package cpus list for each processor. This function is called once
 * per-processor, with the IDs of all other processors in the package list.
 *
 * The 'processor_[start|count]' are populated in the processor's 'package'
 * attribute, with 'start' being the smallest ID in the package list.
 *
 * The 'package_leader_id' of each processor is set to the smallest ID in it's
 * package CPU list.
 *
 * Precondition: The element in the 'processors' list must be initialized with
 * their 'package_leader_id' to their index in the list.
 * E.g. processors[0].package_leader_id = 0.
 */
static bool package_cpus_parser(
	uint32_t processor,
	uint32_t package_cpus_start,
	uint32_t package_cpus_end,
	struct cpuinfo_loongarch_linux_processor* processors) {
	uint32_t processor_start = UINT32_MAX;
	uint32_t processor_count = 0;

	/* If the processor already has a leader, use it. */
	if (bitmask_all(processors[processor].flags, CPUINFO_LINUX_FLAG_PACKAGE_CLUSTER)) {
		processor_start = processors[processor].package_leader_id;
	}

	for (size_t package_cpu = package_cpus_start; package_cpu < package_cpus_end; package_cpu++) {
		if (!bitmask_all(processors[package_cpu].flags, CPUINFO_LINUX_FLAG_VALID)) {
			continue;
		}
		/**
		 * The first valid processor observed is the smallest ID in the
		 * list that attaches to this package.
		 */
		if (processor_start == UINT32_MAX) {
			processor_start = package_cpu;
		}
		processors[package_cpu].package_leader_id = processor_start;
		processor_count++;
	}
	/**
	 * If the cluster flag has not been set, assign the processor start. If
	 * it has been set, only apply the processor start if it's less than the
	 * held value. This can happen if the callback is invoked twice:
	 *
	 * e.g. package_cpus_list=1,10-12
	 */
	if (!bitmask_all(processors[processor].flags, CPUINFO_LINUX_FLAG_PACKAGE_CLUSTER) ||
	    processors[processor].package.processor_start > processor_start) {
		processors[processor].package.processor_start = processor_start;
		processors[processor].package_leader_id = processor_start;
	}
	processors[processor].package.processor_count += processor_count;
	processors[processor].flags |= CPUINFO_LINUX_FLAG_PACKAGE_CLUSTER;
	return true;
}

struct loongarch_cpu_cache_data {
	struct cpuinfo_cache l1i;
	struct cpuinfo_cache l1d;
	struct cpuinfo_cache l2;
	struct cpuinfo_cache l3;
	struct cpuinfo_loongarch_cache_sharing_info l2_sharing;
	struct cpuinfo_loongarch_cache_sharing_info l3_sharing;
	uint32_t l1i_group_index;
	uint32_t l1d_group_index;
	uint32_t l2_group_index;
	uint32_t l3_group_index;
	bool has_caches;
};

/* Initialization for the LoongArch Linux system. */
void cpuinfo_loongarch_linux_init(void) {
	struct cpuinfo_loongarch_linux_processor* loongarch_linux_processors = NULL;
	struct cpuinfo_processor* processors = NULL;
	struct cpuinfo_package* packages = NULL;
	struct cpuinfo_cluster* clusters = NULL;
	struct cpuinfo_core* cores = NULL;
	struct cpuinfo_uarch_info* uarchs = NULL;
	struct cpuinfo_cache* l1i = NULL;
	struct cpuinfo_cache* l1d = NULL;
	struct cpuinfo_cache* l2 = NULL;
	struct cpuinfo_cache* l3 = NULL;
	struct loongarch_cpu_cache_data* cpu_caches = NULL;
	uint32_t* l2_group_min_cpus = NULL;
	uint32_t* l2_group_cpu_counts = NULL;
	uint32_t* l3_group_min_cpus = NULL;
	uint32_t* l3_group_cpu_counts = NULL;
	const struct cpuinfo_processor** linux_cpu_to_processor_map = NULL;
	const struct cpuinfo_core** linux_cpu_to_core_map = NULL;
	uint32_t* linux_cpu_to_uarch_index_map = NULL;

	/**
	 * The interesting set of processors are the number of 'present'
	 * processors on the system. There may be more 'possible' processors,
	 * but processor information cannot be gathered on non-present
	 * processors.
	 *
	 * Note: For SoCs, it is largely the case that all processors are known
	 * at boot and no processors are hotplugged at runtime, so the
	 * 'present' and 'possible' list is often the same.
	 *
	 * Note: This computes the maximum processor ID of the 'present'
	 * processors. It is not a count of the number of processors on the
	 * system.
	 */
	const uint32_t max_processor_id =
		1 + cpuinfo_linux_get_max_present_processor(cpuinfo_linux_get_max_processors_count());
	if (max_processor_id == 0) {
		cpuinfo_log_error("failed to discover any processors");
		return;
	}

	/**
	 * Allocate space to store all processor information. This array is
	 * sized to the max processor ID as opposed to the number of 'present'
	 * processors, to leverage pointer math in the common utility functions.
	 */
	loongarch_linux_processors = calloc(max_processor_id, sizeof(struct cpuinfo_loongarch_linux_processor));
	if (loongarch_linux_processors == NULL) {
		cpuinfo_log_error(
			"failed to allocate %zu bytes for %" PRIu32 " processors.",
			max_processor_id * sizeof(struct cpuinfo_loongarch_linux_processor),
			max_processor_id);
		goto cleanup;
	}

	/**
	 * Attempt to detect all processors and apply the corresponding flag to
	 * each processor struct that we find.
	 */
	if (!cpuinfo_linux_detect_present_processors(
		    max_processor_id,
		    &loongarch_linux_processors->flags,
		    sizeof(struct cpuinfo_loongarch_linux_processor),
		    CPUINFO_LINUX_FLAG_PRESENT | CPUINFO_LINUX_FLAG_VALID)) {
		cpuinfo_log_error("failed to detect present processors");
		goto cleanup;
	}

	/* Populate ISA structure with hwcap information. */
#if CPUINFO_ARCH_LOONGARCH64
	cpuinfo_loongarch64_linux_decode_isa_from_hwcap(&cpuinfo_isa);
#endif

	/* Decode vendor and uarch via CPUCFG PRID if available. */
	enum cpuinfo_vendor vendor = cpuinfo_vendor_unknown;
	enum cpuinfo_uarch uarch = cpuinfo_uarch_unknown;
#if CPUINFO_ARCH_LOONGARCH64
	cpuinfo_loongarch64_linux_decode_vendor_uarch_from_cpucfg(&cpuinfo_isa, &vendor, &uarch);
#endif
	uint32_t cache_baseinfo = 0;
	bool has_cache_baseinfo = cpuinfo_isa.cpucfg && cpucfg(CPUCFG_REG_CACHE_BASEINFO, &cache_baseinfo);

	/* Populate processor information. */
	for (size_t processor = 0; processor < max_processor_id; processor++) {
		if (!bitmask_all(loongarch_linux_processors[processor].flags, CPUINFO_LINUX_FLAG_VALID)) {
			continue;
		}
		loongarch_linux_processors[processor].processor.linux_id = processor;
		loongarch_linux_processors[processor].core_leader_id = processor;
		loongarch_linux_processors[processor].cluster_leader_id = processor;
		loongarch_linux_processors[processor].package_leader_id = processor;
	}

	/* Populate core information. */
	for (size_t processor = 0; processor < max_processor_id; processor++) {
		if (!bitmask_all(loongarch_linux_processors[processor].flags, CPUINFO_LINUX_FLAG_VALID)) {
			continue;
		}

		/* Populate processor start and count information. */
		if (!cpuinfo_linux_detect_core_cpus(
			    max_processor_id,
			    processor,
			    (cpuinfo_siblings_callback)core_cpus_parser,
			    loongarch_linux_processors)) {
			cpuinfo_log_error("failed to detect core cpus for processor %zu.", processor);
			goto cleanup;
		}

		/* Populate core ID information. */
		if (cpuinfo_linux_get_processor_core_id(
			    processor, &loongarch_linux_processors[processor].core.core_id)) {
			loongarch_linux_processors[processor].flags |= CPUINFO_LINUX_FLAG_CORE_ID;
		}

		/**
		 * Populate the vendor and uarch of this core from this
		 * processor. When the final 'cores' list is constructed, only
		 * the values from the core leader will be honored.
		 */
		loongarch_linux_processors[processor].core.vendor = vendor;
		loongarch_linux_processors[processor].core.uarch = uarch;

		/* Populate frequency information of this core. */
		uint32_t frequency = cpuinfo_linux_get_processor_cur_frequency(processor);
		if (frequency != 0) {
			loongarch_linux_processors[processor].core.frequency = frequency;
			loongarch_linux_processors[processor].flags |= CPUINFO_LINUX_FLAG_CUR_FREQUENCY;
		}
	}

	/* Populate cluster information. */
	for (size_t processor = 0; processor < max_processor_id; processor++) {
		if (!bitmask_all(loongarch_linux_processors[processor].flags, CPUINFO_LINUX_FLAG_VALID)) {
			continue;
		}
		if (!cpuinfo_linux_detect_cluster_cpus(
			    max_processor_id,
			    processor,
			    (cpuinfo_siblings_callback)cluster_cpus_parser,
			    loongarch_linux_processors)) {
			/* Fall back to package topology when cluster_cpus_list is absent. */
			if (!cpuinfo_linux_detect_package_cpus(
				    max_processor_id,
				    processor,
				    (cpuinfo_siblings_callback)cluster_cpus_parser,
				    loongarch_linux_processors)) {
				cpuinfo_log_warning("failed to detect cluster cpus for processor %zu.", processor);
				goto cleanup;
			}
		}

		/**
		 * Populate the vendor, uarch and frequency of this cluster from
		 * this logical processor. When the 'clusters' list is
		 * constructed, only the values from the cluster leader will be
		 * honored.
		 */
		loongarch_linux_processors[processor].cluster.vendor =
			loongarch_linux_processors[processor].core.vendor;
		loongarch_linux_processors[processor].cluster.uarch = loongarch_linux_processors[processor].core.uarch;
		loongarch_linux_processors[processor].cluster.frequency =
			loongarch_linux_processors[processor].core.frequency;
	}

	/* Populate package information. */
	for (size_t processor = 0; processor < max_processor_id; processor++) {
		if (!bitmask_all(loongarch_linux_processors[processor].flags, CPUINFO_LINUX_FLAG_VALID)) {
			continue;
		}
		if (!cpuinfo_linux_detect_package_cpus(
			    max_processor_id,
			    processor,
			    (cpuinfo_siblings_callback)package_cpus_parser,
			    loongarch_linux_processors)) {
			cpuinfo_log_warning("failed to detect package cpus for processor %zu.", processor);
			goto cleanup;
		}
	}

	/*
	 * Parse sysfs cache topology before qsort reorders the processor
	 * array. At this point, array index == linux_id.
	 */
	cpu_caches = calloc(max_processor_id, sizeof(struct loongarch_cpu_cache_data));
	if (cpu_caches == NULL) {
		cpuinfo_log_error("failed to allocate cpu cache data");
		goto cleanup;
	}
	for (size_t processor = 0; processor < max_processor_id; processor++) {
		if (!bitmask_all(loongarch_linux_processors[processor].flags, CPUINFO_LINUX_FLAG_VALID)) {
			continue;
		}
		if (cpuinfo_loongarch_linux_parse_cache_from_sysfs(
			    processor,
			    &cpu_caches[processor].l1i,
			    &cpu_caches[processor].l1d,
			    &cpu_caches[processor].l2,
			    &cpu_caches[processor].l3)) {
			cpu_caches[processor].has_caches = true;
		}
		if (has_cache_baseinfo) {
			if (cpu_caches[processor].l2.size != 0 && (cache_baseinfo & (UINT32_C(1) << L2_IU_Inclusive))) {
				cpu_caches[processor].l2.flags |= CPUINFO_CACHE_INCLUSIVE;
			}
			if (cpu_caches[processor].l3.size != 0 && (cache_baseinfo & (UINT32_C(1) << L3_IU_Inclusive))) {
				cpu_caches[processor].l3.flags |= CPUINFO_CACHE_INCLUSIVE;
			}
		}
		if (cpu_caches[processor].l2.size != 0) {
			cpuinfo_loongarch_linux_get_cache_sharing(processor, 2, &cpu_caches[processor].l2_sharing);
		}
		if (cpu_caches[processor].l3.size != 0) {
			cpuinfo_loongarch_linux_get_cache_sharing(processor, 3, &cpu_caches[processor].l3_sharing);
		}
	}

	/**
	 * To efficiently compute the number of unique micro-architectures
	 * present on the system, sort the processor list by micro-architecture
	 * and then scan through the list to count the differences.
	 *
	 * Ensure this is done at the end of composing the processor list - the
	 * parsing functions assume that the position of the processor in the
	 * list matches it's Linux ID, which this sorting operation breaks.
	 */
	qsort(loongarch_linux_processors,
	      max_processor_id,
	      sizeof(struct cpuinfo_loongarch_linux_processor),
	      compare_loongarch_linux_processors);

	/**
	 * Determine the number of *valid* detected processors, cores,
	 * clusters, packages and uarchs in the list.
	 */
	size_t valid_processors_count = 0;
	size_t valid_cores_count = 0;
	size_t valid_clusters_count = 0;
	size_t valid_packages_count = 0;
	size_t valid_uarchs_count = 0;
	enum cpuinfo_uarch last_uarch = cpuinfo_uarch_unknown;
	for (size_t processor = 0; processor < max_processor_id; processor++) {
		if (!bitmask_all(loongarch_linux_processors[processor].flags, CPUINFO_LINUX_FLAG_VALID)) {
			continue;
		}

		/**
		 * All comparisons to the leader id values MUST be done against
		 * the 'linux_id' as opposed to 'processor'. The sort function
		 * above no longer allows us to make the assumption that these
		 * two values are the same.
		 */
		uint32_t linux_id = loongarch_linux_processors[processor].processor.linux_id;

		valid_processors_count++;
		if (loongarch_linux_processors[processor].core_leader_id == linux_id) {
			valid_cores_count++;
		}
		if (loongarch_linux_processors[processor].cluster_leader_id == linux_id) {
			valid_clusters_count++;
		}
		if (loongarch_linux_processors[processor].package_leader_id == linux_id) {
			valid_packages_count++;
		}
		/**
		 * As we've sorted by micro-architecture, when the uarch differs
		 * between two entries, a unique uarch has been observed.
		 */
		if (last_uarch != loongarch_linux_processors[processor].core.uarch || valid_uarchs_count == 0) {
			valid_uarchs_count++;
			last_uarch = loongarch_linux_processors[processor].core.uarch;
		}
	}

	if (valid_processors_count == 0 || valid_cores_count == 0 || valid_clusters_count == 0 ||
	    valid_packages_count == 0) {
		cpuinfo_log_error("no valid processors detected");
		goto cleanup;
	}

	/* Allocate and populate final public ABI structures. */
	processors = calloc(valid_processors_count, sizeof(struct cpuinfo_processor));
	if (processors == NULL) {
		cpuinfo_log_error(
			"failed to allocate %zu bytes for %zu processors.",
			valid_processors_count * sizeof(struct cpuinfo_processor),
			valid_processors_count);
		goto cleanup;
	}

	cores = calloc(valid_cores_count, sizeof(struct cpuinfo_core));
	if (cores == NULL) {
		cpuinfo_log_error(
			"failed to allocate %zu bytes for %zu cores.",
			valid_cores_count * sizeof(struct cpuinfo_core),
			valid_cores_count);
		goto cleanup;
	}

	clusters = calloc(valid_clusters_count, sizeof(struct cpuinfo_cluster));
	if (clusters == NULL) {
		cpuinfo_log_error(
			"failed to allocate %zu bytes for %zu clusters.",
			valid_clusters_count * sizeof(struct cpuinfo_cluster),
			valid_clusters_count);
		goto cleanup;
	}

	packages = calloc(valid_packages_count, sizeof(struct cpuinfo_package));
	if (packages == NULL) {
		cpuinfo_log_error(
			"failed to allocate %zu bytes for %zu packages.",
			valid_packages_count * sizeof(struct cpuinfo_package),
			valid_packages_count);
		goto cleanup;
	}

	uarchs = calloc(valid_uarchs_count, sizeof(struct cpuinfo_uarch_info));
	if (uarchs == NULL) {
		cpuinfo_log_error(
			"failed to allocate %zu bytes for %zu packages.",
			valid_uarchs_count * sizeof(struct cpuinfo_uarch_info),
			valid_uarchs_count);
		goto cleanup;
	}

	linux_cpu_to_processor_map = calloc(max_processor_id, sizeof(struct cpuinfo_processor*));
	if (linux_cpu_to_processor_map == NULL) {
		cpuinfo_log_error(
			"failed to allocate %zu bytes for %" PRIu32 " processor map.",
			max_processor_id * sizeof(struct cpuinfo_processor*),
			max_processor_id);
		goto cleanup;
	}

	linux_cpu_to_core_map = calloc(max_processor_id, sizeof(struct cpuinfo_core*));
	if (linux_cpu_to_core_map == NULL) {
		cpuinfo_log_error(
			"failed to allocate %zu bytes for %" PRIu32 " core map.",
			max_processor_id * sizeof(struct cpuinfo_core*),
			max_processor_id);
		goto cleanup;
	}

	linux_cpu_to_uarch_index_map = calloc(max_processor_id, sizeof(uint32_t));
	if (linux_cpu_to_uarch_index_map == NULL) {
		cpuinfo_log_error(
			"failed to allocate %zu bytes for %" PRIu32 " uarch map.",
			max_processor_id * sizeof(uint32_t),
			max_processor_id);
		goto cleanup;
	}

	/*
	 * Count cache entries from pre-parsed data. L1 caches are per-core
	 * (deduplicated by core_leader_id); L2/L3 are deduplicated by
	 * shared_cpu_list min_cpu.
	 */
	uint32_t l1i_count = 0;
	uint32_t l1d_count = 0;
	uint32_t l2_count = 0;
	uint32_t l3_count = 0;
	bool has_caches = false;

	l2_group_min_cpus = calloc(valid_processors_count, sizeof(uint32_t));
	l2_group_cpu_counts = calloc(valid_processors_count, sizeof(uint32_t));
	l3_group_min_cpus = calloc(valid_processors_count, sizeof(uint32_t));
	l3_group_cpu_counts = calloc(valid_processors_count, sizeof(uint32_t));
	if (l2_group_min_cpus == NULL || l2_group_cpu_counts == NULL || l3_group_min_cpus == NULL ||
	    l3_group_cpu_counts == NULL) {
		cpuinfo_log_error("failed to allocate cache group arrays");
		goto cleanup;
	}

	for (size_t processor = 0; processor < max_processor_id; processor++) {
		if (!bitmask_all(loongarch_linux_processors[processor].flags, CPUINFO_LINUX_FLAG_VALID)) {
			continue;
		}
		uint32_t linux_id = loongarch_linux_processors[processor].processor.linux_id;
		if (cpu_caches[linux_id].has_caches) {
			has_caches = true;
		}
		if (loongarch_linux_processors[processor].core_leader_id == linux_id) {
			if (cpu_caches[linux_id].l1i.size != 0) {
				cpu_caches[linux_id].l1i_group_index = l1i_count++;
			}
			if (cpu_caches[linux_id].l1d.size != 0) {
				cpu_caches[linux_id].l1d_group_index = l1d_count++;
			}
		}
		if (cpu_caches[linux_id].l2.size != 0) {
			uint32_t min_cpu = cpu_caches[linux_id].l2_sharing.min_cpu;
			uint32_t cpu_count = cpu_caches[linux_id].l2_sharing.cpu_count;
			bool seen = false;
			for (uint32_t j = 0; j < l2_count; j++) {
				if (l2_group_min_cpus[j] == min_cpu && l2_group_cpu_counts[j] == cpu_count) {
					cpu_caches[linux_id].l2_group_index = j;
					seen = true;
					break;
				}
			}
			if (!seen) {
				l2_group_min_cpus[l2_count] = min_cpu;
				l2_group_cpu_counts[l2_count] = cpu_count;
				cpu_caches[linux_id].l2_group_index = l2_count;
				l2_count++;
			}
		}
		if (cpu_caches[linux_id].l3.size != 0) {
			uint32_t min_cpu = cpu_caches[linux_id].l3_sharing.min_cpu;
			uint32_t cpu_count = cpu_caches[linux_id].l3_sharing.cpu_count;
			bool seen = false;
			for (uint32_t j = 0; j < l3_count; j++) {
				if (l3_group_min_cpus[j] == min_cpu && l3_group_cpu_counts[j] == cpu_count) {
					cpu_caches[linux_id].l3_group_index = j;
					seen = true;
					break;
				}
			}
			if (!seen) {
				l3_group_min_cpus[l3_count] = min_cpu;
				l3_group_cpu_counts[l3_count] = cpu_count;
				cpu_caches[linux_id].l3_group_index = l3_count;
				l3_count++;
			}
		}
	}

	if (has_caches) {
		if (l1i_count != 0) {
			l1i = calloc(l1i_count, sizeof(struct cpuinfo_cache));
			if (l1i == NULL) {
				cpuinfo_log_error("failed to allocate L1I cache array");
				goto cleanup;
			}
		}
		if (l1d_count != 0) {
			l1d = calloc(l1d_count, sizeof(struct cpuinfo_cache));
			if (l1d == NULL) {
				cpuinfo_log_error("failed to allocate L1D cache array");
				goto cleanup;
			}
		}
		if (l2_count != 0) {
			l2 = calloc(l2_count, sizeof(struct cpuinfo_cache));
			if (l2 == NULL) {
				cpuinfo_log_error("failed to allocate L2 cache array");
				goto cleanup;
			}
		}
		if (l3_count != 0) {
			l3 = calloc(l3_count, sizeof(struct cpuinfo_cache));
			if (l3 == NULL) {
				cpuinfo_log_error("failed to allocate L3 cache array");
				goto cleanup;
			}
		}
	}

	/* Transfer contents of processor list to ABI structures. */
	size_t valid_processors_index = 0;
	size_t valid_cores_index = 0;
	size_t valid_clusters_index = 0;
	size_t valid_packages_index = 0;
	size_t valid_uarchs_index = 0;
	/**
	 * As the processor list is sorted by (uarch, linux_id) and every
	 * group leader is the smallest linux_id in its group, the leader of a
	 * package (or cluster) is the first processor of that group in the
	 * list. This allows core and cluster IDs to be re-numbered from zero
	 * within their parent, and the parent's start/count fields to be
	 * recorded in the core/cluster index space.
	 *
	 * Note: this relies on all processors within a package sharing the
	 * same uarch, which holds for current LoongArch hardware.
	 */
	uint32_t core_id = 0, cluster_id = 0;
	last_uarch = cpuinfo_uarch_unknown;
	for (size_t processor = 0; processor < max_processor_id; processor++) {
		if (!bitmask_all(loongarch_linux_processors[processor].flags, CPUINFO_LINUX_FLAG_VALID)) {
			continue;
		}

		/**
		 * All comparisons to the leader id values MUST be done against
		 * the 'linux_id' as opposed to 'processor'. The sort function
		 * above no longer allows us to make the assumption that these
		 * two values are the same.
		 */
		uint32_t linux_id = loongarch_linux_processors[processor].processor.linux_id;

		/* Create uarch entry if this uarch has not been seen before. */
		if (last_uarch != loongarch_linux_processors[processor].core.uarch || valid_uarchs_index == 0) {
			uarchs[valid_uarchs_index++].uarch = loongarch_linux_processors[processor].core.uarch;
			last_uarch = loongarch_linux_processors[processor].core.uarch;
		}

		/* Copy cpuinfo_processor information. */
		memcpy(&processors[valid_processors_index++],
		       &loongarch_linux_processors[processor].processor,
		       sizeof(struct cpuinfo_processor));

		/* Update uarch processor count. */
		uarchs[valid_uarchs_index - 1].processor_count++;

		/* Copy cpuinfo_package information, if this is the leader. */
		if (loongarch_linux_processors[processor].package_leader_id == linux_id) {
			packages[valid_packages_index] = loongarch_linux_processors[processor].package;
			packages[valid_packages_index].core_start = valid_cores_index;
			packages[valid_packages_index].cluster_start = valid_clusters_index;
			valid_packages_index++;
			/* Core and cluster IDs are unique only within a package. */
			core_id = 0;
			cluster_id = 0;
		}

		/* Copy cpuinfo_cluster information, if this is the leader. */
		if (loongarch_linux_processors[processor].cluster_leader_id == linux_id) {
			clusters[valid_clusters_index] = loongarch_linux_processors[processor].cluster;
			clusters[valid_clusters_index].cluster_id = cluster_id++;
			clusters[valid_clusters_index].core_start = valid_cores_index;
			valid_clusters_index++;
			packages[valid_packages_index - 1].cluster_count++;
		}

		/* Copy cpuinfo_core information, if this is the leader. */
		if (loongarch_linux_processors[processor].core_leader_id == linux_id) {
			cores[valid_cores_index] = loongarch_linux_processors[processor].core;
			cores[valid_cores_index].core_id = core_id++;
			valid_cores_index++;
			/* Update uarch core count. */
			uarchs[valid_uarchs_index - 1].core_count++;
			clusters[valid_clusters_index - 1].core_count++;
			packages[valid_packages_index - 1].core_count++;
		}

		/* Commit pointers on the final structures. */
		processors[valid_processors_index - 1].core = &cores[valid_cores_index - 1];
		processors[valid_processors_index - 1].cluster = &clusters[valid_clusters_index - 1];
		processors[valid_processors_index - 1].package = &packages[valid_packages_index - 1];

		cores[valid_cores_index - 1].cluster = &clusters[valid_clusters_index - 1];
		cores[valid_cores_index - 1].package = &packages[valid_packages_index - 1];

		clusters[valid_clusters_index - 1].package = &packages[valid_packages_index - 1];

		/* Populate cache from pre-parsed sysfs data. */
		if (has_caches) {
			const uint32_t pi = valid_processors_index - 1;
			const uint32_t core_leader_id = loongarch_linux_processors[processor].core_leader_id;
			struct loongarch_cpu_cache_data* cd = &cpu_caches[linux_id];

			if (cpu_caches[core_leader_id].l1i.size != 0 && l1i != NULL) {
				uint32_t j = cpu_caches[core_leader_id].l1i_group_index;
				if (l1i[j].size == 0) {
					l1i[j] = cpu_caches[core_leader_id].l1i;
					l1i[j].processor_start = pi;
					l1i[j].processor_count = 0;
				}
				if (pi < l1i[j].processor_start) {
					l1i[j].processor_start = pi;
				}
				l1i[j].processor_count++;
				processors[pi].cache.l1i = &l1i[j];
			}
			if (cpu_caches[core_leader_id].l1d.size != 0 && l1d != NULL) {
				uint32_t j = cpu_caches[core_leader_id].l1d_group_index;
				if (l1d[j].size == 0) {
					l1d[j] = cpu_caches[core_leader_id].l1d;
					l1d[j].processor_start = pi;
					l1d[j].processor_count = 0;
				}
				if (pi < l1d[j].processor_start) {
					l1d[j].processor_start = pi;
				}
				l1d[j].processor_count++;
				processors[pi].cache.l1d = &l1d[j];
			}
			if (cd->l2.size != 0 && l2 != NULL) {
				uint32_t j = cd->l2_group_index;
				if (l2[j].size == 0) {
					l2[j] = cd->l2;
					l2[j].processor_start = pi;
					l2[j].processor_count = 0;
				}
				if (pi < l2[j].processor_start) {
					l2[j].processor_start = pi;
				}
				l2[j].processor_count++;
				processors[pi].cache.l2 = &l2[j];
			}
			if (cd->l3.size != 0 && l3 != NULL) {
				uint32_t j = cd->l3_group_index;
				if (l3[j].size == 0) {
					l3[j] = cd->l3;
					l3[j].processor_start = pi;
					l3[j].processor_count = 0;
				}
				if (pi < l3[j].processor_start) {
					l3[j].processor_start = pi;
				}
				l3[j].processor_count++;
				processors[pi].cache.l3 = &l3[j];
			}
		}

		linux_cpu_to_processor_map[linux_id] = &processors[valid_processors_index - 1];
		linux_cpu_to_core_map[linux_id] = &cores[valid_cores_index - 1];
		linux_cpu_to_uarch_index_map[linux_id] = valid_uarchs_index - 1;
	}

	/* Commit */
	cpuinfo_processors = processors;
	cpuinfo_processors_count = valid_processors_count;
	cpuinfo_cores = cores;
	cpuinfo_cores_count = valid_cores_count;
	cpuinfo_clusters = clusters;
	cpuinfo_clusters_count = valid_clusters_count;
	cpuinfo_packages = packages;
	cpuinfo_packages_count = valid_packages_count;
	cpuinfo_uarchs = uarchs;
	cpuinfo_uarchs_count = valid_uarchs_count;
	cpuinfo_cache[cpuinfo_cache_level_1i] = l1i;
	cpuinfo_cache[cpuinfo_cache_level_1d] = l1d;
	cpuinfo_cache[cpuinfo_cache_level_2] = l2;
	cpuinfo_cache[cpuinfo_cache_level_3] = l3;
	cpuinfo_cache_count[cpuinfo_cache_level_1i] = l1i_count;
	cpuinfo_cache_count[cpuinfo_cache_level_1d] = l1d_count;
	cpuinfo_cache_count[cpuinfo_cache_level_2] = l2_count;
	cpuinfo_cache_count[cpuinfo_cache_level_3] = l3_count;
	cpuinfo_max_cache_size = cpuinfo_compute_max_cache_size(&processors[0]);

	cpuinfo_linux_cpu_max = max_processor_id;
	cpuinfo_linux_cpu_to_processor_map = linux_cpu_to_processor_map;
	cpuinfo_linux_cpu_to_core_map = linux_cpu_to_core_map;
	cpuinfo_linux_cpu_to_uarch_index_map = linux_cpu_to_uarch_index_map;

	__sync_synchronize();

	cpuinfo_is_initialized = true;

	/* Mark all public structures NULL to prevent cleanup from erasing them.
	 */
	processors = NULL;
	cores = NULL;
	clusters = NULL;
	packages = NULL;
	uarchs = NULL;
	l1i = l1d = l2 = l3 = NULL;
	linux_cpu_to_processor_map = NULL;
	linux_cpu_to_core_map = NULL;
	linux_cpu_to_uarch_index_map = NULL;
cleanup:
	free(loongarch_linux_processors);
	free(processors);
	free(cores);
	free(clusters);
	free(packages);
	free(uarchs);
	free(l1i);
	free(l1d);
	free(l2);
	free(l3);
	free(cpu_caches);
	free(l2_group_min_cpus);
	free(l2_group_cpu_counts);
	free(l3_group_min_cpus);
	free(l3_group_cpu_counts);
	free(linux_cpu_to_processor_map);
	free(linux_cpu_to_core_map);
	free(linux_cpu_to_uarch_index_map);
}
