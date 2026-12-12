#include <gtest/gtest.h>

#include "WW3D2/renderstats.h"

TEST(RenderStats, DistinctKeysAreCountedPerFrame)
{
	RenderStats stats;
	stats.noteMeshDraw(1);
	stats.noteMeshDraw(1);
	stats.noteMeshDraw(2);
	stats.endFrame();
	stats.noteMeshDraw(1);
	stats.endFrame();
	EXPECT_EQ(stats.meshDraws.load(), 4u);
	EXPECT_EQ(stats.meshKeys.load(), 3u);
	EXPECT_EQ(stats.frames.load(), 2u);
}

TEST(RenderStats, KeysSurviveGrowthAndZeroIsAKey)
{
	RenderStats stats;
	for (int round = 0; round < 2; ++round)
	{
		for (std::uint64_t key = 0; key < 5000; ++key)
		{
			stats.noteMeshDraw(key);
			stats.noteMeshDraw(key * 7919u);
		}
		stats.endFrame();
	}
	EXPECT_EQ(stats.meshKeys.load(), 2u * 9999u);
	EXPECT_EQ(stats.meshDraws.load(), 4u * 5000u);
}

TEST(RenderStats, AllocationsAreSummedOverFrames)
{
	RenderStats stats;
	stats.endFrame(7);
	stats.endFrame(5);
	stats.endFrame();
	EXPECT_EQ(stats.allocations.load(), 12u);
	EXPECT_EQ(stats.frames.load(), 3u);
}

TEST(RenderStats, CombineDependsOnOrderAndValue)
{
	EXPECT_NE(RenderStats::combine(RenderStats::combine(0, 1), 2), RenderStats::combine(RenderStats::combine(0, 2), 1));
	EXPECT_NE(RenderStats::combine(0, 1), RenderStats::combine(0, 2));
}
