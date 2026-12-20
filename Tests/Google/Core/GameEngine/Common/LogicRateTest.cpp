#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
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

TEST(LogicRateTest, HordeAnchorBrakesAtExactBoundaryLikeBlackrootLegTwo)
{
	const float braking = 10.0f / 3.0f;
	EXPECT_NEAR(LogicRate::hordeAnchorBrakeSpeed(30.0f, braking), 2.0f * braking, 1e-3f);
	EXPECT_NEAR(LogicRate::hordeAnchorBrakeSpeed(16.6667f, braking), braking, 1e-3f);
	const auto steps = hordeBrakeSteps(10.0f, braking, 29.9999f, 12);
	const float expected[] = { 6.6667f, 6.6667f, 3.3333f, 3.3333f, 3.3333f, 3.3333f, 3.3333f };
	ASSERT_EQ(steps.size(), 7u);
	for (size_t i = 0; i < steps.size(); ++i)
		EXPECT_NEAR(steps[i], expected[i], 0.05f) << i;
}

TEST(LogicRateTest, HordeAnchorMoveEndsOnceItHasStoppedAtAPlainDestination)
{
	EXPECT_TRUE(LogicRate::hordeAnchorHasStoppedAtDestination(true, 0.94f, 1.0f, 0.0f));
	EXPECT_TRUE(LogicRate::hordeAnchorHasStoppedAtDestination(true, 1.0f, 1.0f, 0.0f));
	EXPECT_FALSE(LogicRate::hordeAnchorHasStoppedAtDestination(true, 0.94f, 1.0f, 3.0f));
	EXPECT_FALSE(LogicRate::hordeAnchorHasStoppedAtDestination(true, 15.0f, 1.0f, 0.0f));
	EXPECT_FALSE(LogicRate::hordeAnchorHasStoppedAtDestination(false, 0.94f, 1.0f, 0.0f));
}

TEST(LogicRateTest, LargeRectangleRestOffsetOfAScriptOrderIsTwoCellsWestFromEveryDirection)
{
	for (float angle = 0.0f; angle < 360.0f; angle += 30.0f)
	{
		const float radians = angle * 0.017453292f;
		const auto offset = LogicRate::largeRectangleRestOffset(LogicRate::RestSource::Script,
			505.0f + 300.0f * std::cos(radians), 1005.0f + 300.0f * std::sin(radians), 505.0f, 1005.0f);
		EXPECT_FLOAT_EQ(offset.x, -20.0f) << angle;
		EXPECT_FLOAT_EQ(offset.y, 0.0f) << angle;
	}
}

TEST(LogicRateTest, LargeRectangleRestOffsetIsZeroWithoutAnOrderSource)
{
	const auto offset = LogicRate::largeRectangleRestOffset(LogicRate::RestSource::None, 805.0f, 1005.0f, 505.0f, 1005.0f);
	EXPECT_FLOAT_EQ(offset.x, 0.0f);
	EXPECT_FLOAT_EQ(offset.y, 0.0f);
}

TEST(LogicRateTest, LargeRectangleRestOffsetOfAPlayerOrderWalksBackTowardTheStart)
{
	struct Vector { float startX; float startY; float x; float y; };
	const Vector vectors[] = {
		{ 805.0f, 1005.0f, 20.0f, 0.0f },
		{ 765.0f, 1155.0f, 20.0f, 10.0f },
		{ 655.0f, 1265.0f, 10.0f, 20.0f },
		{ 505.0f, 1305.0f, 0.0f, 20.0f },
		{ 355.0f, 1265.0f, -10.0f, 20.0f },
		{ 245.0f, 1155.0f, -20.0f, 10.0f },
		{ 205.0f, 1005.0f, -20.0f, 0.0f },
		{ 245.0f, 855.0f, -20.0f, -10.0f },
		{ 355.0f, 745.0f, -10.0f, -20.0f },
		{ 505.0f, 705.0f, 0.0f, -20.0f },
		{ 655.0f, 745.0f, 10.0f, -20.0f },
		{ 765.0f, 855.0f, 20.0f, -10.0f },
	};
	for (const Vector& v : vectors)
	{
		const auto offset = LogicRate::largeRectangleRestOffset(LogicRate::RestSource::Player, v.startX, v.startY, 505.0f, 1005.0f);
		EXPECT_FLOAT_EQ(offset.x, v.x) << v.startX << "," << v.startY;
		EXPECT_FLOAT_EQ(offset.y, v.y) << v.startX << "," << v.startY;
	}
}

TEST(LogicRateTest, LargeRectangleRestOffsetOfAPlayerOrderStepsInYFirstOnAnExactDiagonal)
{
	for (float length : { 60.0f, 200.0f })
	{
		const auto offset = LogicRate::largeRectangleRestOffset(LogicRate::RestSource::Player, 505.0f + length, 1005.0f + length, 505.0f, 1005.0f);
		EXPECT_FLOAT_EQ(offset.x, 10.0f) << length;
		EXPECT_FLOAT_EQ(offset.y, 20.0f) << length;
	}
}

TEST(LogicRateTest, LargeRectangleRestOffsetOfAPlayerOrderHandlesAStartOnTheGoalAndABoundary)
{
	const auto onGoal = LogicRate::largeRectangleRestOffset(LogicRate::RestSource::Player, 505.0f, 1005.0f, 505.0f, 1005.0f);
	EXPECT_FLOAT_EQ(onGoal.x, 0.0f);
	EXPECT_FLOAT_EQ(onGoal.y, 0.0f);
	const auto close = LogicRate::largeRectangleRestOffset(LogicRate::RestSource::Player, 515.0f, 1005.0f, 505.0f, 1005.0f);
	EXPECT_FLOAT_EQ(close.x, 20.0f);
	EXPECT_FLOAT_EQ(close.y, 0.0f);
}

TEST(LogicRateTest, SwoopStrikeWindowIsTwoSteps)
{
	EXPECT_FLOAT_EQ(LogicRate::SWOOP_STRIKE_REMAINING_STEPS, 2.0f);
}
