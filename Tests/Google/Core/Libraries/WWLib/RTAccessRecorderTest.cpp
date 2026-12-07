#include <gtest/gtest.h>

#include "rtaccessrecorder.h"

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

#ifdef RTS_RT_ACCESS_RECORDER

namespace
{

std::string g_testOutPath;

class RTAccessTestEnv : public ::testing::Environment
{
public:
	void SetUp() override
	{
		g_testOutPath = "/tmp/rt_access_recorder_test_" + std::to_string(getpid()) + ".tsv";
		setenv("GENERALSX_RT_ACCESS_OUT", g_testOutPath.c_str(), 1);
		setenv("GENERALSX_RT_ACCESS_GUARD", "0", 1);
	}

	void TearDown() override
	{
		if (!g_testOutPath.empty())
			std::remove(g_testOutPath.c_str());
	}
};

::testing::Environment* const g_rtAccessEnv = ::testing::AddGlobalTestEnvironment(new RTAccessTestEnv());

const std::string& outPath()
{
	return g_testOutPath;
}

std::string conflictColumn(const std::string& path, const std::string& field)
{
	std::ifstream in(path);
	std::string line;
	if (!std::getline(in, line))
		return "";
	while (std::getline(in, line))
	{
		std::vector<std::string> cols;
		std::stringstream ss(line);
		std::string col;
		while (std::getline(ss, col, '\t'))
			cols.push_back(col);
		if (cols.size() >= 6 && cols[0] == field)
			return cols.back();
	}
	return "";
}

}

TEST(RTAccessRecorderTest, PhaseIsPerThread)
{
	RTAccessRecorder::setPhase(RTAccessPhase::LogicUpdate);
	std::thread other([] {
		RTAccessRecorder::setPhase(RTAccessPhase::Draw);
		EXPECT_EQ(RTAccessRecorder::currentPhase(), RTAccessPhase::Draw);
	});
	other.join();
	EXPECT_EQ(RTAccessRecorder::currentPhase(), RTAccessPhase::LogicUpdate);
	RTAccessRecorder::setPhase(RTAccessPhase::None);
}

TEST(RTAccessRecorderTest, ConflictRuleMatchesFencedRenderThread)
{
	auto bit = [](RTAccessPhase p) { return 1u << static_cast<uint32_t>(p); };
	EXPECT_TRUE(RTAccessRecorder::phasesConflict(bit(RTAccessPhase::LogicUpdate), bit(RTAccessPhase::Draw)));
	EXPECT_TRUE(RTAccessRecorder::phasesConflict(bit(RTAccessPhase::Draw), bit(RTAccessPhase::PostDraw)));
	EXPECT_FALSE(RTAccessRecorder::phasesConflict(bit(RTAccessPhase::Prepare), bit(RTAccessPhase::Draw)));
	EXPECT_FALSE(RTAccessRecorder::phasesConflict(bit(RTAccessPhase::LogicUpdate), bit(RTAccessPhase::PostDraw)));
}

TEST(RTAccessRecorderTest, DifferentObjectsDoNotConflict)
{
	int a = 0;
	int b = 0;
	RTAccessRecorder::reset();
	{
		RT_ACCESS_PHASE_SCOPE(RTAccessPhase::LogicUpdate);
		RT_ACCESS_WRITE_OBJ("Test.field", &a);
	}
	{
		RT_ACCESS_PHASE_SCOPE(RTAccessPhase::Draw);
		RT_ACCESS_READ_OBJ("Test.field", &b);
	}
	RTAccessRecorder::dump();
	EXPECT_EQ(conflictColumn(outPath(), "Test.field"), "no");
}

TEST(RTAccessRecorderTest, SameObjectConflicts)
{
	int a = 0;
	RTAccessRecorder::reset();
	{
		RT_ACCESS_PHASE_SCOPE(RTAccessPhase::LogicUpdate);
		RT_ACCESS_WRITE_OBJ("Test.field", &a);
	}
	{
		RT_ACCESS_PHASE_SCOPE(RTAccessPhase::Draw);
		RT_ACCESS_READ_OBJ("Test.field", &a);
	}
	RTAccessRecorder::dump();
	EXPECT_EQ(conflictColumn(outPath(), "Test.field"), "yes");
}

TEST(RTAccessRecorderTest, FieldWideAccessStillConflicts)
{
	RTAccessRecorder::reset();
	{
		RT_ACCESS_PHASE_SCOPE(RTAccessPhase::LogicUpdate);
		RT_ACCESS_WRITE("Test.field");
	}
	{
		RT_ACCESS_PHASE_SCOPE(RTAccessPhase::Draw);
		RT_ACCESS_READ("Test.field");
	}
	RTAccessRecorder::dump();
	EXPECT_EQ(conflictColumn(outPath(), "Test.field"), "yes");
}

TEST(RTAccessRecorderTest, LoadPhaseIsNotOverriddenByNestedDraw)
{
	RT_ACCESS_PHASE_SCOPE(RTAccessPhase::Load);
	{
		RT_ACCESS_PHASE_SCOPE(RTAccessPhase::Draw);
		EXPECT_EQ(RTAccessRecorder::currentPhase(), RTAccessPhase::Load);
	}
	EXPECT_EQ(RTAccessRecorder::currentPhase(), RTAccessPhase::Load);
}

TEST(RTAccessRecorderTest, LoadPhaseNeverConflicts)
{
	auto bit = [](RTAccessPhase p) { return 1u << static_cast<uint32_t>(p); };
	EXPECT_FALSE(RTAccessRecorder::phasesConflict(bit(RTAccessPhase::Load), bit(RTAccessPhase::Draw)));
	EXPECT_FALSE(RTAccessRecorder::phasesConflict(bit(RTAccessPhase::LogicUpdate), bit(RTAccessPhase::Load)));
	EXPECT_FALSE(RTAccessRecorder::phasesConflict(bit(RTAccessPhase::Draw), bit(RTAccessPhase::Load)));
	EXPECT_FALSE(RTAccessRecorder::phasesConflict(bit(RTAccessPhase::Load), bit(RTAccessPhase::LogicUpdate)));
}

extern "C" void rtAccessTestAnchor() {}

TEST(RTAccessRecorderTest, CallerSiteNamesExportedSymbol)
{
	EXPECT_NE(RTAccessRecorder::formatCallerSite(reinterpret_cast<uintptr_t>(&rtAccessTestAnchor)).find("rtAccessTestAnchor"), std::string::npos);
	EXPECT_EQ(RTAccessRecorder::formatCallerSite(1u).rfind("?+0x", 0), 0u);
}

TEST(RTAccessRecorderTest, PublishObjectClearsPreDrawWritesOnly)
{
	int a = 0;
	int b = 0;
	int c = 0;
	RTAccessRecorder::reset();
	{
		RT_ACCESS_PHASE_SCOPE(RTAccessPhase::LogicUpdate);
		RT_ACCESS_WRITE_OBJ("Test.prepub", &a);
		RT_ACCESS_WRITE_OBJ("Test.raced", &b);
		RT_ACCESS_WRITE_OBJ("Test.postpub", &c);
	}
	RT_ACCESS_PUBLISH_OBJ(&a);
	RT_ACCESS_PUBLISH_OBJ(&c);
	{
		RT_ACCESS_PHASE_SCOPE(RTAccessPhase::Draw);
		RT_ACCESS_READ_OBJ("Test.prepub", &a);
		RT_ACCESS_READ_OBJ("Test.raced", &b);
		RT_ACCESS_READ_OBJ("Test.postpub", &c);
	}
	RT_ACCESS_PUBLISH_OBJ(&b);
	{
		RT_ACCESS_PHASE_SCOPE(RTAccessPhase::LogicUpdate);
		RT_ACCESS_WRITE_OBJ("Test.postpub", &c);
	}
	RTAccessRecorder::dump();
	EXPECT_EQ(conflictColumn(outPath(), "Test.prepub"), "no");
	EXPECT_EQ(conflictColumn(outPath(), "Test.raced"), "yes");
	EXPECT_EQ(conflictColumn(outPath(), "Test.postpub"), "yes");
}

TEST(RTAccessRecorderTest, RetireObjectSeparatesReusedAddressAndKeepsPriorConflict)
{
	int cleanAddr = 0;
	int racedAddr = 0;
	RTAccessRecorder::reset();
	{
		RT_ACCESS_PHASE_SCOPE(RTAccessPhase::Draw);
		RT_ACCESS_READ_OBJ("Test.reusedClean", &cleanAddr);
		RT_ACCESS_READ_OBJ("Test.reusedRaced", &racedAddr);
	}
	{
		RT_ACCESS_PHASE_SCOPE(RTAccessPhase::LogicUpdate);
		RT_ACCESS_WRITE_OBJ("Test.reusedRaced", &racedAddr);
	}
	RT_ACCESS_RETIRE_OBJ(&cleanAddr);
	RT_ACCESS_RETIRE_OBJ(&racedAddr);
	{
		RT_ACCESS_PHASE_SCOPE(RTAccessPhase::LogicUpdate);
		RT_ACCESS_WRITE_OBJ("Test.reusedClean", &cleanAddr);
	}
	RT_ACCESS_PUBLISH_OBJ(&cleanAddr);
	{
		RT_ACCESS_PHASE_SCOPE(RTAccessPhase::Draw);
		RT_ACCESS_READ_OBJ("Test.reusedClean", &cleanAddr);
	}
	RTAccessRecorder::dump();
	EXPECT_EQ(conflictColumn(outPath(), "Test.reusedClean"), "no");
	EXPECT_EQ(conflictColumn(outPath(), "Test.reusedRaced"), "yes");
}

#endif
