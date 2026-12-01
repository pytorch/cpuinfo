#include <gtest/gtest.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <sys/stat.h>
#include <unistd.h>

extern "C" uint32_t cpuinfo_linux_count_sme_compute_units(const char* cpu_path);

namespace {

class SMEComputeUnitsTest : public ::testing::Test {
       protected:
	void SetUp() override {
		char path[] = "/tmp/cpuinfo-sme-XXXXXX";
		ASSERT_NE(nullptr, mkdtemp(path));
		root_ = path;
	}

	void TearDown() override {
		for (const std::string& file : files_) {
			EXPECT_EQ(0, unlink(file.c_str()));
		}
		for (auto directory = directories_.rbegin(); directory != directories_.rend(); ++directory) {
			EXPECT_EQ(0, rmdir(directory->c_str()));
		}
		EXPECT_EQ(0, rmdir(root_.c_str()));
	}

	void AddDirectory(const std::string& relative_path) {
		const std::string path = root_ + "/" + relative_path;
		ASSERT_EQ(0, mkdir(path.c_str(), 0700));
		directories_.push_back(path);
	}

	void AddCPU(const char* name, const char* value) {
		const std::string cpu = name;
		AddDirectory(cpu);
		AddDirectory(cpu + "/regs");
		AddDirectory(cpu + "/regs/identification");
		if (value != nullptr) {
			const std::string path = root_ + "/" + cpu + "/regs/identification/smidr_el1";
			std::ofstream file(path);
			ASSERT_TRUE(file.is_open());
			file << value << '\n';
			file.close();
			files_.push_back(path);
		}
	}

	static std::string SMIDR(uint32_t sharing, uint32_t nsmc, uint32_t affinity, uint32_t affinity2 = 0) {
		const uint64_t value =
			((uint64_t)nsmc << 56) | ((uint64_t)affinity2 << 32) | ((uint64_t)sharing << 13) | affinity;
		std::ostringstream text;
		text << "0x" << std::hex << value;
		return text.str();
	}

	void AddCPU(const char* name, const std::string& smidr) {
		AddCPU(name, smidr.c_str());
	}

	std::string root_;
	std::vector<std::string> files_;
	std::vector<std::string> directories_;
};

TEST_F(SMEComputeUnitsTest, CountsPrivateSMCUs) {
	AddCPU("cpu0", SMIDR(2, 0, 0));
	AddCPU("cpu1", SMIDR(2, 0, 0));

	EXPECT_EQ(2, cpuinfo_linux_count_sme_compute_units(root_.c_str()));
}

TEST_F(SMEComputeUnitsTest, DeduplicatesSharedSMCUsByAffinity) {
	AddCPU("cpu0", SMIDR(3, 0, 0x123));
	AddCPU("cpu1", SMIDR(3, 1, 0x123));
	AddCPU("cpu2", SMIDR(3, 2, 0x456));
	AddCPU("cpu3", SMIDR(3, 0, 0x123, 1));

	EXPECT_EQ(6, cpuinfo_linux_count_sme_compute_units(root_.c_str()));
}

TEST_F(SMEComputeUnitsTest, HandlesImplementationDefinedSharing) {
	AddCPU("cpu0", SMIDR(0, 0, 0));
	AddCPU("cpu1", SMIDR(0, 1, 7));
	AddCPU("cpu2", SMIDR(0, 1, 7));

	EXPECT_EQ(3, cpuinfo_linux_count_sme_compute_units(root_.c_str()));
}

TEST_F(SMEComputeUnitsTest, CountsPrivateSMCUsWithNonzeroAffinity2) {
	AddCPU("cpu0", SMIDR(0, 0, 0, 1));
	AddCPU("cpu1", SMIDR(0, 0, 0, 1));

	EXPECT_EQ(2, cpuinfo_linux_count_sme_compute_units(root_.c_str()));
}

TEST_F(SMEComputeUnitsTest, CountsOneUnitForRepeatedDeviceRegisters) {
	for (uint32_t cpu = 0; cpu < 10; cpu++) {
		const std::string name = "cpu" + std::to_string(cpu);
		AddCPU(name.c_str(), "0x0000000041116000");
	}

	EXPECT_EQ(1, cpuinfo_linux_count_sme_compute_units(root_.c_str()));
}

TEST_F(SMEComputeUnitsTest, CombinesPrivateAndSharedUnits) {
	AddCPU("cpu0", SMIDR(2, 0, 0));
	AddCPU("cpu2", SMIDR(3, 0, 7));
	AddCPU("cpu4", SMIDR(3, 2, 7));
	AddCPU("cpu6", SMIDR(3, 1, 7));
	AddCPU("cpu8", SMIDR(2, 0, 0));

	EXPECT_EQ(5, cpuinfo_linux_count_sme_compute_units(root_.c_str()));
}

TEST_F(SMEComputeUnitsTest, TreatsReservedNSMCConservatively) {
	AddCPU("cpu0", SMIDR(3, 0xF, 9));
	AddCPU("cpu1", SMIDR(3, 0xF, 9));

	EXPECT_EQ(1, cpuinfo_linux_count_sme_compute_units(root_.c_str()));
}

TEST_F(SMEComputeUnitsTest, IgnoresMissingMalformedAndReservedRegisters) {
	AddCPU("cpu0", nullptr);
	AddCPU("cpu1", "not-a-register");
	AddCPU("cpu2", SMIDR(1, 0, 0));
	AddCPU("cpuX", SMIDR(2, 0, 0));

	EXPECT_EQ(0, cpuinfo_linux_count_sme_compute_units(root_.c_str()));
}

TEST(SMEComputeUnitsMissingDirectoryTest, ReturnsUnknown) {
	EXPECT_EQ(0, cpuinfo_linux_count_sme_compute_units("/path/that/does/not/exist"));
}

} // namespace
