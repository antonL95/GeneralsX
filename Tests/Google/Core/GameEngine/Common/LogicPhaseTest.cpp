#include <gtest/gtest.h>

#include "GameLogic/LogicPhase.h"

#include <atomic>

TEST(LogicPhaseTest, RequireSerialPassesOutsidePhase)
{
	LogicPhase::requireSerial("outside");
	LogicPhase::parallelFor(4, 1, [](std::size_t, std::size_t) {});
	LogicPhase::requireSerial("after");
}

TEST(LogicPhaseDeathTest, RequireSerialCrashesInsidePhase)
{
	testing::GTEST_FLAG(death_test_style) = "threadsafe";
	EXPECT_DEATH(
		LogicPhase::parallelFor(1, 1, [](std::size_t, std::size_t) { LogicPhase::requireSerial("draw"); }),
		"LOGIC PHASE VIOLATION draw");
}

TEST(LogicPhaseTest, InPhaseOnlyWhileAChunkRuns)
{
	EXPECT_FALSE(LogicPhase::inPhase());
	std::atomic<int> inside{0};
	LogicPhase::parallelFor(16, 1, [&](std::size_t, std::size_t)
	{
		if (LogicPhase::inPhase())
			++inside;
	});
	EXPECT_EQ(inside.load(), 16);
	EXPECT_FALSE(LogicPhase::inPhase());
}

TEST(LogicPhaseTest, WorkerCountClamp)
{
	EXPECT_EQ(LogicPhase::resolveWorkers("99", 16), 8u);
	EXPECT_EQ(LogicPhase::resolveWorkers("-1", 16), 0u);
	EXPECT_EQ(LogicPhase::resolveWorkers("3", 2), 3u);
	EXPECT_EQ(LogicPhase::resolveWorkers(nullptr, 16), 4u);
	EXPECT_EQ(LogicPhase::resolveWorkers("", 5), 3u);
	EXPECT_EQ(LogicPhase::resolveWorkers(nullptr, 2), 0u);
	EXPECT_EQ(LogicPhase::resolveWorkers(nullptr, 0), 0u);
}

TEST(LogicPhaseTest, SerialListNamesPhases)
{
	using LogicPhase::Phase;
	EXPECT_EQ(LogicPhase::serialMask(nullptr), 0u);
	EXPECT_EQ(LogicPhase::serialMask("prefetch"), 1u << unsigned(Phase::Prefetch));
	EXPECT_EQ(LogicPhase::serialMask("gather,crc"), (1u << unsigned(Phase::Gather)) | (1u << unsigned(Phase::Crc)));
	EXPECT_EQ(LogicPhase::serialMask("narrow gather"), (1u << unsigned(Phase::Narrow)) | (1u << unsigned(Phase::Gather)));
}

TEST(LogicPhaseTest, TemporariesPhaseMayUseTheHeap)
{
	LogicPhase::requireHeap("outside");
	LogicPhase::parallelFor(4, 1, [](std::size_t, std::size_t) { LogicPhase::requireHeap("allocate"); }, LogicPhase::Heap::Temporaries);
}

TEST(LogicPhaseDeathTest, HeapIsForbiddenByDefaultAndAfterATemporariesPhase)
{
	testing::GTEST_FLAG(death_test_style) = "threadsafe";
	EXPECT_DEATH(
		{
			LogicPhase::parallelFor(1, 1, [](std::size_t, std::size_t) {}, LogicPhase::Heap::Temporaries);
			LogicPhase::parallelFor(1, 1, [](std::size_t, std::size_t) { LogicPhase::requireHeap("allocate"); });
		},
		"LOGIC PHASE VIOLATION allocate");
}

TEST(LogicPhaseDeathTest, TemporariesPhaseStillRequiresSerialState)
{
	testing::GTEST_FLAG(death_test_style) = "threadsafe";
	EXPECT_DEATH(
		LogicPhase::parallelFor(1, 1, [](std::size_t, std::size_t) { LogicPhase::requireSerial("draw"); }, LogicPhase::Heap::Temporaries),
		"LOGIC PHASE VIOLATION draw");
}

namespace
{
void runTemporaries(const LogicPhase::Job &job)
{
	LogicPhase::checkTemporaries(true);
	LogicPhase::parallelFor(1, 1, job, LogicPhase::Heap::Temporaries);
	LogicPhase::checkTemporaries(false);
}
}

TEST(LogicPhaseTest, BlocksFreedInTheSamePhasePass)
{
	int blocks[3];
	runTemporaries([&](std::size_t, std::size_t)
	{
		LogicPhase::heapAllocated(&blocks[0]);
		LogicPhase::heapAllocated(&blocks[1]);
		LogicPhase::heapReleased(&blocks[0]);
		LogicPhase::heapAllocated(&blocks[2]);
		LogicPhase::heapReleased(&blocks[2]);
		LogicPhase::heapReleased(&blocks[1]);
	});
	LogicPhase::heapReleased(&blocks[0]);
}

TEST(LogicPhaseDeathTest, BlockOutlivingThePhaseCrashes)
{
	testing::GTEST_FLAG(death_test_style) = "threadsafe";
	int block = 0;
	EXPECT_DEATH(
		runTemporaries([&](std::size_t, std::size_t) { LogicPhase::heapAllocated(&block); }),
		"LOGIC PHASE VIOLATION heap block outlives the phase");
}

TEST(LogicPhaseDeathTest, ReleasingAnOlderBlockCrashesEvenWhenCountsBalance)
{
	testing::GTEST_FLAG(death_test_style) = "threadsafe";
	int older = 0;
	int newer = 0;
	EXPECT_DEATH(
		runTemporaries([&](std::size_t, std::size_t)
		{
			LogicPhase::heapAllocated(&newer);
			LogicPhase::heapReleased(&older);
		}),
		"LOGIC PHASE VIOLATION heap block from before the phase freed");
}
