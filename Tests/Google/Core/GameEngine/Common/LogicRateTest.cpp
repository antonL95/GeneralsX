#include <gtest/gtest.h>

#include <algorithm>
#include <vector>

#include "Common/LogicRate.h"
#include "Common/RotwkDuration.h"

#include "GameClient/ClientTime.h"

static_assert(LogicRate::FRAMES_PER_SECOND == 5);

TEST(LogicRateTest, RateIsFiveHz)
{
	EXPECT_EQ(LogicRate::FRAMES_PER_SECOND, 5);
	EXPECT_EQ(LogicRate::SECONDS_PER_FRAME_REAL, 1.0f / 5.0f);
	EXPECT_EQ(LogicRate::MSEC_PER_FRAME_REAL, 200.0f);
	EXPECT_EQ(LogicRate::FRAMES_PER_MSEC_REAL, 5.0f / 1000.0f);
	EXPECT_EQ(LogicRate::FRAMES_PER_SECOND_REAL, 5.0f);
}

TEST(LogicRateTest, RotwkDurationMatchesLogicRate)
{
	EXPECT_EQ(RotwkDuration::FRAMES_PER_SECOND, 5u);
	EXPECT_EQ(RotwkDuration::retailFrames(1000), 5u);
	EXPECT_EQ(RotwkDuration::retailFrames(200), 1u);
	EXPECT_EQ(RotwkDuration::retailFrames(201), 2u);
}

TEST(LogicRateTest, MatchesBuildOnlyAtFive)
{
	EXPECT_TRUE(LogicRate::matchesBuild(5));
	EXPECT_FALSE(LogicRate::matchesBuild(0));
	EXPECT_FALSE(LogicRate::matchesBuild(30));
}

TEST(LogicRateTest, ClientFramesPerLogicStepIsSix)
{
	EXPECT_EQ(ClientTime::FRAMES_PER_LOGIC_STEP, 6);
}

TEST(LogicRateTest, DeterministicStepInvariantMathMatchesExpectedValues)
{
	EXPECT_FLOAT_EQ(LogicRate::pow6(0.0f), 0.0f);
	EXPECT_FLOAT_EQ(LogicRate::pow6(1.0f), 1.0f);
	EXPECT_NEAR(LogicRate::pow6(0.9f), 0.531441f, 1e-6f);
	EXPECT_NEAR(LogicRate::pow6(0.85f), 0.3771495f, 1e-6f);
	EXPECT_NEAR(LogicRate::pow6(0.6f), 0.046656f, 1e-6f);
	EXPECT_FLOAT_EQ(LogicRate::expNeg(-1.0f), 1.0f);
	EXPECT_FLOAT_EQ(LogicRate::expNeg(0.0f), 1.0f);
	EXPECT_NEAR(LogicRate::expNeg(0.69314718f), 0.5f, 1e-6f);
	EXPECT_NEAR(LogicRate::expNeg(1.0f), 0.36787944f, 1e-6f);
	const float nearLimit = LogicRate::expNeg(79.7f);
	EXPECT_GT(nearLimit, 0.0f);
	EXPECT_LT(nearLimit, 1e-34f);
	EXPECT_FLOAT_EQ(LogicRate::expNeg(80.0f), 0.0f);
	EXPECT_FLOAT_EQ(LogicRate::expNeg(120.0f), 0.0f);
	EXPECT_NEAR(LogicRate::expDecayFactor(5.0f), 1.0f - 0.36787944f, 1e-6f);
}

TEST(LogicRateTest, FiveHzFrictionRateReductionUsesActualBaseFriction)
{
	const float dt = LogicRate::SECONDS_PER_FRAME_REAL;
	const float base10 = LogicRate::expDecayFactor(10.0f);
	const float retention10 = (1.0f - base10) / LogicRate::expNeg(3.0f * dt);
	const float extra10 = (1.0f - retention10) - base10;
	EXPECT_NEAR(base10 + extra10, LogicRate::expDecayFactor(7.0f), 1e-5f);

	const float base1 = LogicRate::expDecayFactor(1.0f);
	const float retention1 = (1.0f - base1) / LogicRate::expNeg(3.0f * dt);
	const float extra1 = (1.0f - retention1) - base1;
	EXPECT_LT(base1 + extra1, 0.0f);
}

TEST(LogicRateTest, DistanceAfterStepSubtractsTheStepTravelled)
{
	EXPECT_FLOAT_EQ(LogicRate::distanceAfterStep(84.021f, 20.0f), 64.021f);
	EXPECT_LT(LogicRate::distanceAfterStep(84.021f, 20.0f), 84.0f);
	EXPECT_FLOAT_EQ(LogicRate::distanceAfterStep(10.0f, 0.0f), 10.0f);
}

TEST(LogicRateTest, RetailTravelFloorMatchesMeasuredMountedHeroCreep)
{
	EXPECT_FLOAT_EQ(LogicRate::RETAIL_TRAVEL_FLOOR_PER_STEP, 0.1f);
}

TEST(LogicRateTest, HordeRefreshIsTwoSteps)
{
	EXPECT_EQ(LogicRate::HORDE_REFRESH_STEPS, 2u);
	EXPECT_EQ(LogicRate::HORDE_REFRESH_STEPS * 200, 400u);
}

namespace
{
std::vector<float> hordeBrakeSteps(float speed, float braking, float distance, int count)
{
	std::vector<float> steps;
	for (int i = 0; i < count && distance > 0.0f; ++i)
	{
		float next = LogicRate::hordeAnchorBrakeSpeed(distance, braking);
		next = std::clamp(next, speed - braking, speed + braking);
		next = std::min(next, distance);
		steps.push_back(next);
		speed = next;
		distance -= next;
	}
	return steps;
}
}

TEST(LogicRateTest, HordeAnchorBrakesMonotonicallyLikeTheOriginalRangerHorde)
{
	const auto steps = hordeBrakeSteps(13.0f, 13.0f / 3.0f, 34.03f, 12);
	const float expected[] = { 8.667f, 8.667f, 4.333f, 4.333f, 4.333f, 3.7f };
	ASSERT_EQ(steps.size(), 6u);
	for (size_t i = 0; i < steps.size(); ++i)
		EXPECT_NEAR(steps[i], expected[i], 0.05f) << i;
}

TEST(LogicRateTest, HordeAnchorBrakesMonotonicallyLikeTheOriginalKnightHorde)
{
	const auto steps = hordeBrakeSteps(5.0f, 2.5f, 9.53f, 12);
	const float expected[] = { 2.5f, 2.5f, 2.5f, 2.03f };
	ASSERT_EQ(steps.size(), 4u);
	for (size_t i = 0; i < steps.size(); ++i)
		EXPECT_NEAR(steps[i], expected[i], 0.05f) << i;
}

TEST(LogicRateTest, HordeAnchorStopsFifteenShortOfItsGoal)
{
	EXPECT_FLOAT_EQ(LogicRate::HORDE_ANCHOR_STOP_SHORT, 15.0f);
}

TEST(LogicRateTest, HordeAnchorStopsShortOnlyAtAPlainMoveDestination)
{
	EXPECT_FLOAT_EQ(LogicRate::hordeAnchorStopShort(true), 15.0f);
	EXPECT_FLOAT_EQ(LogicRate::hordeAnchorStopShort(false), 0.0f);
}

TEST(LogicRateTest, HordeAnchorMoveEndsOnceItHasStoppedShortOfAPlainDestination)
{
	EXPECT_TRUE(LogicRate::hordeAnchorHasStoppedShort(true, 14.94f, 1.0f, 0.0f));
	EXPECT_TRUE(LogicRate::hordeAnchorHasStoppedShort(true, 15.0000004f, 1.0f, 0.0f));
	EXPECT_FALSE(LogicRate::hordeAnchorHasStoppedShort(true, 14.94f, 1.0f, 3.0f));
	EXPECT_FALSE(LogicRate::hordeAnchorHasStoppedShort(true, 40.0f, 1.0f, 0.0f));
	EXPECT_FALSE(LogicRate::hordeAnchorHasStoppedShort(false, 14.94f, 1.0f, 0.0f));
}

TEST(LogicRateTest, SwoopStrikeWindowIsTwoSteps)
{
	EXPECT_FLOAT_EQ(LogicRate::SWOOP_STRIKE_REMAINING_STEPS, 2.0f);
}
