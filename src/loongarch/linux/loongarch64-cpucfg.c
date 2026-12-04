#include <stdint.h>

#include <loongarch/api.h>
#include <loongarch/cpucfg.h>
#include <loongarch/linux/api.h>
#include <loongarch/prid.h>

/*
 * LoongArch processors report identification info via the `cpucfg`
 * instruction, see loongarch/prid.h.
 */
void cpuinfo_loongarch64_linux_decode_vendor_uarch_from_cpucfg(
	const struct cpuinfo_loongarch_isa isa[restrict static 1],
	enum cpuinfo_vendor vendor[restrict static 1],
	enum cpuinfo_uarch uarch[restrict static 1]) {
	/* In case of failure, report unknown. */
	*vendor = cpuinfo_vendor_unknown;
	*uarch = cpuinfo_uarch_unknown;
	if (!isa->cpucfg) {
		return;
	}
	uint32_t prid = 0;
	if (cpucfg(CPUCFG_REG_PRID, &prid)) {
		cpuinfo_loongarch_decode_vendor_uarch(prid, vendor, uarch);
	}
}
