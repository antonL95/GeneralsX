#include <gtest/gtest.h>

#include <algorithm>
#include <vector>

#include "Common/LogicRate.h"
#include "Common/RotwkDuration.h"

namespace
{
struct ScopedLogicRate
{
	int previous;
	explicit ScopedLogicRate(int fps) : previous(LogicRate::framesPerSecond())
	{
		LogicRate::setFramesPerSecond(fps);
	}
	~ScopedLogicRate()
	{
		LogicRate::setFramesPerSecond(previous);
	}
};
}

TEST(LogicRateTest, DefaultRateIsThirtyHz)
{
	EXPECT_EQ(LogicRate::framesPerSecond(), 30);
	EXPECT_FALSE(LogicRate::isRetailRate());
	EXPECT_FLOAT_EQ(LogicRate::framesPerSecondReal(), 30.0f);
	EXPECT_FLOAT_EQ(LogicRate::secondsPerFrameReal(), 1.0f / 30.0f);
	EXPECT_FLOAT_EQ(LogicRate::framesPerMsecReal(), 30.0f / 1000.0f);
	EXPECT_FLOAT_EQ(LogicRate::msecPerFrameReal(), 1000.0f / 30.0f);
}

TEST(LogicRateTest, RetailFiveHzUpdatesDerivedValuesAndNoOpQuantization)
{
	ScopedLogicRate guard(5);
	EXPECT_EQ(LogicRate::framesPerSecond(), 5);
	EXPECT_TRUE(LogicRate::isRetailRate());
	EXPECT_FLOAT_EQ(LogicRate::framesPerSecondReal(), 5.0f);
	EXPECT_FLOAT_EQ(LogicRate::secondsPerFrameReal(), 0.2f);
	EXPECT_FLOAT_EQ(LogicRate::framesPerMsecReal(), 0.005f);
	EXPECT_FLOAT_EQ(LogicRate::msecPerFrameReal(), 200.0f);
	EXPECT_EQ(RotwkDuration::engineFrames(1, static_cast<unsigned int>(LogicRate::framesPerSecond())), 1u);
	EXPECT_EQ(RotwkDuration::engineFrames(12, static_cast<unsigned int>(LogicRate::framesPerSecond())), 12u);
}

TEST(LogicRateTest, RejectsUnsupportedRates)
{
	ScopedLogicRate guard(5);
	LogicRate::setFramesPerSecond(15);
	EXPECT_EQ(LogicRate::framesPerSecond(), 5);
	LogicRate::setFramesPerSecond(0);
	EXPECT_EQ(LogicRate::framesPerSecond(), 5);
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
	ScopedLogicRate guard(5);
	EXPECT_NEAR(LogicRate::expDecayFactor(5.0f), 1.0f - 0.36787944f, 1e-6f);
}

TEST(LogicRateTest, ClassDRetailQuantizationActiveAt30AndNoOpAt5)
{
	{
		ScopedLogicRate guard(30);
		const unsigned int fps = static_cast<unsigned int>(LogicRate::framesPerSecond());
		const unsigned int step = fps / RotwkDuration::FRAMES_PER_SECOND;
		EXPECT_EQ(step, 6u);
		EXPECT_EQ(RotwkDuration::engineFrames(1, fps), 6u);
		EXPECT_EQ(RotwkDuration::engineFrames(RotwkDuration::retailFrames(200), fps), 6u);
		EXPECT_EQ(RotwkDuration::engineFrames(RotwkDuration::retailFrames(201), fps), 12u);
		EXPECT_EQ(RotwkDuration::engineFrames(40, fps), 240u);
	}
	{
		ScopedLogicRate guard(5);
		const unsigned int fps = static_cast<unsigned int>(LogicRate::framesPerSecond());
		const unsigned int step = fps / RotwkDuration::FRAMES_PER_SECOND;
		EXPECT_EQ(step, 1u);
		EXPECT_EQ(RotwkDuration::engineFrames(1, fps), 1u);
		EXPECT_EQ(RotwkDuration::engineFrames(RotwkDuration::retailFrames(200), fps), 1u);
		EXPECT_EQ(RotwkDuration::engineFrames(RotwkDuration::retailFrames(201), fps), 2u);
		EXPECT_EQ(RotwkDuration::engineFrames(40, fps), 40u);
		for (unsigned int frame = 0; frame < 10; ++frame)
			EXPECT_EQ(frame % step, 0u);
	}
}

TEST(LogicRateTest, FiveHzFrictionRateReductionUsesActualBaseFriction)
{
	ScopedLogicRate guard(5);
	const float dt = LogicRate::secondsPerFrameReal();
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

TEST(LogicRateTest, HordeRefreshIntervalIsEightFramesAtThirtyHzAndTwoStepsAtFiveHz)
{
	EXPECT_EQ(LogicRate::hordeRefreshInterval(30), 8u);
	EXPECT_EQ(LogicRate::hordeRefreshInterval(5), 2u);
	EXPECT_EQ(LogicRate::hordeRefreshInterval(5) * 200, 400u);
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

TEST(LogicRateTest, SwoopStrikeWindowIsOneStepAtThirtyHzAndTwoStepsAtFiveHz)
{
	EXPECT_FLOAT_EQ(LogicRate::swoopStrikeRemainingSteps(30), 1.0f);
	EXPECT_FLOAT_EQ(LogicRate::swoopStrikeRemainingSteps(5), 2.0f);
}

TEST(LogicRateTest, SwoopApproachEndsInRangeOnlyAtFiveHz)
{
	EXPECT_FALSE(LogicRate::swoopApproachEndsInRange(30));
	EXPECT_TRUE(LogicRate::swoopApproachEndsInRange(5));
}
