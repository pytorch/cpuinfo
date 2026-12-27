#include <gtest/gtest.h>

#include <cpuinfo-mock.h>
#include <cpuinfo.h>

extern "C" {
#include <x86/api.h>
}

static constexpr uint32_t x2apic_flag = UINT32_C(0x00200000);

/* AMD Ryzen 7 9700X (8 cores, 16 threads), read on APIC ID 3 with x2APIC hidden by firmware. */
static constexpr cpuid_regs ryzen_leaf1 = {0x00B40F40, 0x03100800, 0x7ED8320B, 0x178BFBFF};
static cpuinfo_mock_cpuid ryzen_dump[] = {
	{0x80000001, 0, 0x00B40F40, 0x00000000, 0x75C237FF, 0x2FD3FBFF},
	{0x80000008, 0, 0x00003030, 0x791EF257, 0x0000400F, 0x00010000},
	{0x0000000B, 0, 0x00000001, 0x00000002, 0x00000100, 0x00000003},
	{0x0000000B, 1, 0x00000004, 0x00000010, 0x00000201, 0x00000003},
	{0x0000000B, 2, 0x00000000, 0x00000000, 0x00000002, 0x00000003},
};
static constexpr size_t ryzen_entries = sizeof(ryzen_dump) / sizeof(ryzen_dump[0]);
static constexpr size_t ryzen_entries_without_leaf_b = 2;

static cpuinfo_x86_topology detect(cpuid_regs leaf1, size_t entries) {
	cpuinfo_mock_set_cpuid(ryzen_dump, entries);
	cpuinfo_x86_topology topology = {};
	cpuinfo_x86_detect_topology(0x10, UINT32_C(0x80000028), leaf1, &topology);
	return topology;
}

static void expect_smt_topology(const cpuinfo_x86_topology& topology) {
	EXPECT_EQ(3, topology.apic_id);
	EXPECT_EQ(0, topology.thread_bits_offset);
	EXPECT_EQ(1, topology.thread_bits_length);
	EXPECT_EQ(1, topology.core_bits_offset);
	EXPECT_EQ(4, topology.core_bits_length);
}

TEST(X86_TOPOLOGY, amd_x2apic_hidden) {
	expect_smt_topology(detect(ryzen_leaf1, ryzen_entries));
}

TEST(X86_TOPOLOGY, amd_x2apic_visible) {
	cpuid_regs leaf1 = ryzen_leaf1;
	leaf1.ecx |= x2apic_flag;
	expect_smt_topology(detect(leaf1, ryzen_entries));
}

TEST(X86_TOPOLOGY, amd_leaf_b_not_implemented) {
	const cpuinfo_x86_topology topology = detect(ryzen_leaf1, ryzen_entries_without_leaf_b);
	EXPECT_EQ(3, topology.apic_id);
	EXPECT_EQ(0, topology.thread_bits_length);
	EXPECT_EQ(0, topology.core_bits_offset);
	EXPECT_EQ(4, topology.core_bits_length);
}
