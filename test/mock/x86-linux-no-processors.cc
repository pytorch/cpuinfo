#include <gtest/gtest.h>

#include <cpuinfo-mock.h>
#include <cpuinfo.h>

/*
 * A kernel_max of 4294967295 makes the system processor count wrap to zero,
 * which clamps the possible and present counts to zero along with it. With no
 * /proc/cpuinfo to fall back on there is nothing to report, and initialization
 * must fail instead of touching the empty processor array.
 */
static cpuinfo_mock_file filesystem[] = {
	{"/sys/devices/system/cpu/kernel_max", 11, "4294967295\n", 0},
	{"/sys/devices/system/cpu/possible", 4, "0-3\n", 0},
	{"/sys/devices/system/cpu/present", 4, "0-3\n", 0},
	{nullptr, 0, nullptr, 0},
};

TEST(X86_LINUX_NO_PROCESSORS, initialization_fails) {
	ASSERT_FALSE(cpuinfo_initialize());
}

int main(int argc, char* argv[]) {
	cpuinfo_mock_filesystem(filesystem);
	::testing::InitGoogleTest(&argc, argv);
	return RUN_ALL_TESTS();
}
