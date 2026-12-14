/*
 * Reworked for cpuinfo from Arm's SMCU detection in ggml's KleidiAI backend:
 * https://github.com/ggml-org/llama.cpp/blob/132753bf4e52b1a8bda8f6ec33f1785bd80470da/ggml/src/ggml-cpu/kleidiai/kleidiai.cpp
 */

#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <dirent.h>

#include <cpuinfo/log.h>
#include <linux/api.h>

struct smcu_group {
	uint32_t id;
	uint32_t count;
};

uint32_t cpuinfo_linux_count_sme_compute_units(const char* cpu_path) {
	DIR* cpu_dir = opendir(cpu_path);
	if (cpu_dir == NULL) {
		cpuinfo_log_debug("failed to open %s for SME compute unit detection", cpu_path);
		return 0;
	}

	uint32_t total = 0;
	struct smcu_group* groups = NULL;
	size_t groups_count = 0;
	size_t groups_capacity = 0;
	bool valid = true;
	const struct dirent* entry = NULL;
	while ((entry = readdir(cpu_dir)) != NULL) {
		const char* name = entry->d_name;
		if (strncmp(name, "cpu", 3) != 0) {
			continue;
		}
		const size_t digits = strspn(name + 3, "0123456789");
		if (digits == 0 || name[3 + digits] != '\0') {
			continue;
		}

		char path[512];
		const int length = snprintf(path, sizeof(path), "%s/%s/regs/identification/smidr_el1", cpu_path, name);
		if (length < 0 || (size_t)length >= sizeof(path)) {
			continue;
		}

		FILE* file = fopen(path, "r");
		if (file == NULL) {
			continue;
		}
		uint64_t smidr = 0;
		const bool parsed = fscanf(file, "%" SCNx64, &smidr) == 1;
		fclose(file);
		if (!parsed) {
			continue;
		}

		const uint32_t sharing = (uint32_t)((smidr >> 13) & 3);
		if (sharing == 1) {
			continue; /* Reserved SH encoding. */
		}
		const uint32_t affinity = (uint32_t)(smidr & UINT64_C(0xFFF));
		uint32_t additional_units = 1;
		/* SH == 0 uses the low Affinity field to indicate sharing. */
		if (sharing == 3 || (sharing == 0 && affinity != 0)) {
			const uint32_t affinity2 = (uint32_t)((smidr >> 32) & UINT64_C(0xFFFFF));
			const uint32_t id = (affinity2 << 12) | affinity;
			const uint32_t nsmc = (uint32_t)((smidr >> 56) & 15);
			/* Reserved NSMC is conservatively treated as one SMCU. */
			const uint32_t units = nsmc == 15 ? 1 : nsmc + 1;
			size_t group = 0;
			while (group < groups_count && groups[group].id != id) {
				group++;
			}
			if (group == groups_count) {
				if (groups_count == groups_capacity) {
					const size_t capacity = groups_capacity == 0 ? 4 : groups_capacity * 2;
					if (capacity < groups_capacity ||
					    capacity > SIZE_MAX / sizeof(struct smcu_group)) {
						valid = false;
						break;
					}
					struct smcu_group* resized =
						realloc(groups, capacity * sizeof(struct smcu_group));
					if (resized == NULL) {
						valid = false;
						break;
					}
					groups = resized;
					groups_capacity = capacity;
				}
				groups[groups_count++] = (struct smcu_group){.id = id, .count = 0};
			}
			if (units <= groups[group].count) {
				continue;
			}
			/* Count only the increase, so repeated CPUs never double-count a group. */
			additional_units = units - groups[group].count;
			groups[group].count = units;
		}
		if (UINT32_MAX - total < additional_units) {
			valid = false;
			break;
		}
		total += additional_units;
	}
	closedir(cpu_dir);
	free(groups);
	return valid ? total : 0;
}
