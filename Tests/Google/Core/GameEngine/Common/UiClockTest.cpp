#include "GameClient/AptPlayer.h"
#include "GameClient/UiClock.h"

#include <gtest/gtest.h>

#include <thread>

namespace
{
	AptTimeline stopAtFour()
	{
		std::vector<AptFrame> frames(10);
		AptAction stop;
		stop.kind = AptAction::Kind::Stop;
		frames[4].actions.push_back(stop);
		return AptTimeline::fromFrames(frames, 33, {});
	}
}

TEST(UiClock, FrozenReturnsZero)
{
	UiClock clock;
	clock.setMode(UiClock::Mode::Frozen);
	clock.tick();
	EXPECT_EQ(clock.elapsedSinceLastTick(), 0u);
}

TEST(UiClock, StepReturnsStep)
{
	UiClock clock;
	clock.setMode(UiClock::Mode::Step, 16);
	clock.tick();
	EXPECT_EQ(clock.elapsedSinceLastTick(), 16u);
	clock.tick();
	EXPECT_EQ(clock.elapsedSinceLastTick(), 16u);
}

TEST(UiClock, RealAdvancesWithTime)
{
	UiClock clock;
	clock.setMode(UiClock::Mode::Real);
	clock.tick();
	EXPECT_EQ(clock.elapsedSinceLastTick(), 0u);
	std::this_thread::sleep_for(std::chrono::milliseconds(25));
	clock.tick();
	EXPECT_GE(clock.elapsedSinceLastTick(), 20u);
}

TEST(UiClock, ParsesModes)
{
	UiClock::Mode mode = UiClock::Mode::Real;
	UnsignedInt step = 1;
	EXPECT_TRUE(UiClock::parseMode("frozen", mode, step));
	EXPECT_EQ(mode, UiClock::Mode::Frozen);
	EXPECT_TRUE(UiClock::parseMode("step:33", mode, step));
	EXPECT_EQ(mode, UiClock::Mode::Step);
	EXPECT_EQ(step, 33u);
	EXPECT_FALSE(UiClock::parseMode("step:0", mode, step));
	EXPECT_FALSE(UiClock::parseMode("fast", mode, step));
}

TEST(UiClock, StallCatchesUpWithoutSkippingStop)
{
	const AptTimeline timeline = stopAtFour();
	AptPlayer player(timeline, {});
	UiClock clock;
	clock.setMode(UiClock::Mode::Step, 500);
	clock.tick();
	player.advance(clock.elapsedSinceLastTick());
	EXPECT_EQ(player.frameOf(""), 4);
}
