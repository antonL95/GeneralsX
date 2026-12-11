#include <gtest/gtest.h>

#include "WWLib/syncclock.cpp"

#include <algorithm>
#include <cmath>

namespace
{
struct ClockRun
{
	unsigned int maxDelta = 0;
	unsigned int minDelta = ~0u;
	unsigned int total = 0;
	unsigned int frames = 0;
};

ClockRun simulate(float renderFps, float seconds, int logicEveryFrames)
{
	ClockRun run;
	const float frameMs = 1000.0f / renderFps;
	const int frames = static_cast<int>(std::lround(seconds * renderFps));
	const unsigned int start = SyncClock::Get_Sync_Time();
	unsigned int previous = start;
	for (int i = 0; i < frames; ++i)
	{
		SyncClock::Update_Logic_Frame_Time(frameMs);
		SyncClock::Sync(i % logicEveryFrames == 0);
		const unsigned int now = SyncClock::Get_Sync_Time();
		run.maxDelta = std::max(run.maxDelta, now - previous);
		run.minDelta = std::min(run.minDelta, now - previous);
		previous = now;
		++run.frames;
	}
	run.total = previous - start;
	return run;
}
}

TEST(SyncClock, SyncTimeAdvancesEveryRenderFrameAt60FpsWith5HzLogic)
{
	const ClockRun run = simulate(60.0f, 2.0f, 12);
	EXPECT_LE(run.maxDelta, 17u);
	EXPECT_GE(run.minDelta, 16u);
	EXPECT_NEAR(static_cast<float>(run.total), 2000.0f, 2.0f);
}

TEST(SyncClock, SyncTimeAdvancesEveryRenderFrameAt120FpsWith5HzLogic)
{
	const ClockRun run = simulate(120.0f, 2.0f, 24);
	EXPECT_LE(run.maxDelta, 9u);
	EXPECT_GE(run.minDelta, 8u);
	EXPECT_NEAR(static_cast<float>(run.total), 2000.0f, 2.0f);
}

#include "WW3D2/mapperoffset.h"

TEST(SyncClock, StepTimeCommitsOnlyOnLogicFrames)
{
	unsigned int stepFrames = 0;
	for (int i = 0; i < 24; ++i)
	{
		SyncClock::Update_Logic_Frame_Time(1000.0f / 120.0f);
		SyncClock::Sync(i % 24 == 0);
		stepFrames += SyncClock::Get_Step_Frame_Time() != 0 ? 1u : 0u;
	}
	EXPECT_EQ(stepFrames, 1u);
	EXPECT_LE(SyncClock::Get_Step_Time(), SyncClock::Get_Sync_Time());
	EXPECT_LE(SyncClock::Get_Sync_Time() - SyncClock::Get_Step_Time(), 200u);
}

TEST(MapperOffset, LinearOffsetGrowsEveryRenderFrameAt60FpsWith5HzLogic)
{
	const float perMs = 0.3f * 0.001f;
	float offset = 0.0f;
	unsigned int last = SyncClock::Get_Sync_Time();
	int frozen = 0;
	float biggestJump = 0.0f;
	for (int i = 0; i < 120; ++i)
	{
		SyncClock::Update_Logic_Frame_Time(1000.0f / 60.0f);
		SyncClock::Sync(i % 12 == 0);
		const unsigned int now = SyncClock::Get_Sync_Time();
		const float next = MapperOffset::linear(offset, perMs, now - last, true, 100.0f);
		if (next == offset)
			++frozen;
		biggestJump = std::max(biggestJump, next - offset);
		offset = next;
		last = now;
	}
	EXPECT_EQ(frozen, 0);
	EXPECT_LT(biggestJump, perMs * 18.0f);
	EXPECT_NEAR(offset, perMs * 2000.0f, perMs * 4.0f);
}

TEST(MapperOffset, WrapsIntoUnitRangeWithoutClampFix)
{
	EXPECT_NEAR(MapperOffset::linear(0.9f, 0.001f, 200, false, 1.0f), 0.1f, 1e-4f);
	EXPECT_FLOAT_EQ(MapperOffset::linear(0.9f, 0.01f, 100, true, 1.0f), 1.0f);
}
