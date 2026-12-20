#include <cmath>
#include <gtest/gtest.h>

#include "Common/RotwkDuration.h"
#include "GameLogic/RotwkLocomotorRules.h"

namespace
{
RotwkLocomotorRules::Resolved zeroFallback()
{
	return {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
}
}

TEST(RotwkLocomotorRulesTest, FootChargeProjectsTheChargedBrakingRate)
{
	using RotwkLocomotorRules::shouldBrakeFootMove;
	const float rate = 13.0f / 3.0f;
	EXPECT_TRUE(shouldBrakeFootMove(22.2534f, 2 * rate, rate, 2));
	EXPECT_FALSE(shouldBrakeFootMove(22.3235f, 2 * rate, rate, 2));
	EXPECT_FALSE(shouldBrakeFootMove(22.4033f, 2 * rate, rate, 2));
	EXPECT_TRUE(shouldBrakeFootMove(40.202f, 13, rate, 3));
	EXPECT_FALSE(shouldBrakeFootMove(40.5016f, 13, rate, 3));
	EXPECT_FALSE(shouldBrakeFootMove(40.902f, 13, rate, 3));
	EXPECT_TRUE(shouldBrakeFootMove(11.503f, 13, rate, 3));
	EXPECT_FALSE(shouldBrakeFootMove(15, rate, rate, 1));
	EXPECT_FALSE(shouldBrakeFootMove(41, 20, 20, 1));
	EXPECT_TRUE(shouldBrakeFootMove(28.89f, 10, 4, 3));
	EXPECT_FALSE(shouldBrakeFootMove(28.91f, 10, 4, 3));
}

TEST(RotwkLocomotorRulesTest, FootMoveProjectsOneStepBeforeTestingTheDiscreteStop)
{
	using RotwkLocomotorRules::shouldBrakeFootMove;
	const float rate = 10.0f / 3.0f;
	EXPECT_TRUE(shouldBrakeFootMove(30.75f, 10, rate, 3));
	EXPECT_FALSE(shouldBrakeFootMove(31.0f, 10, rate, 3));
	EXPECT_TRUE(shouldBrakeFootMove(17.085f, 2 * rate, rate, 2));
	EXPECT_FALSE(shouldBrakeFootMove(17.335f, 2 * rate, rate, 2));
	EXPECT_FALSE(shouldBrakeFootMove(20.0f, 0, rate, 0));
}

TEST(RotwkLocomotorRulesTest, InitialPlacementRequiresStationaryPivotingGroundHero)
{
	using RotwkLocomotorRules::keepsInitialPosition;
	EXPECT_TRUE(keepsInitialPosition(true, true, false, 1, 0, 0));
	EXPECT_FALSE(keepsInitialPosition(false, true, false, 1, 0, 0));
	EXPECT_FALSE(keepsInitialPosition(true, false, false, 1, 0, 0));
	EXPECT_FALSE(keepsInitialPosition(true, true, true, 1, 0, 0));
	EXPECT_FALSE(keepsInitialPosition(true, true, false, 0, 0, 0));
	EXPECT_FALSE(keepsInitialPosition(true, true, false, 1, 1, 0));
	EXPECT_FALSE(keepsInitialPosition(true, true, false, 1, 0, 0.01f));
}

TEST(RotwkLocomotorRulesTest, OnlyStationaryScriptedPositionFacesUseTheCenter)
{
	using RotwkLocomotorRules::facesFromCenter;
	EXPECT_TRUE(facesFromCenter(true, true, true, false, 0.0f));
	EXPECT_FALSE(facesFromCenter(false, true, true, false, 0.0f));
	EXPECT_FALSE(facesFromCenter(true, false, true, false, 0.0f));
	EXPECT_FALSE(facesFromCenter(true, true, false, false, 0.0f));
	EXPECT_FALSE(facesFromCenter(true, true, true, true, 0.0f));
	EXPECT_FALSE(facesFromCenter(true, true, true, false, 0.1f));
}

TEST(RotwkLocomotorRulesTest, RearOpeningRequiresGradualAccelerationAndBraking)
{
	using namespace RotwkLocomotorRules;
	Authored motion{};
	motion.accelerationFrames = 5;
	motion.brakingFrames = 3;
	EXPECT_TRUE(hasGradualRearApproach(motion));
	motion.accelerationFrames = 1;
	EXPECT_FALSE(hasGradualRearApproach(motion));
	motion.brakingFrames = 1;
	EXPECT_FALSE(hasGradualRearApproach(motion));
	motion.accelerationFrames = 5;
	EXPECT_FALSE(hasGradualRearApproach(motion));
}

TEST(RotwkLocomotorRulesTest, RearApproachStartsOnlyAtRestWithTargetBehind)
{
	using namespace RotwkLocomotorRules;
	EXPECT_TRUE(startsRearApproach(0.0f, FULL_TURN / 2.0f));
	EXPECT_FALSE(startsRearApproach(0.1f, FULL_TURN / 2.0f));
	EXPECT_FALSE(startsRearApproach(0.0f, FULL_TURN / 4.0f));
	EXPECT_FALSE(startsRearApproach(0.0f, 0.0f));
}

TEST(RotwkLocomotorRulesTest, RearApproachUsesHeadingBeforeTurnForAcceleration)
{
	using namespace RotwkLocomotorRules;
	const float step = FULL_TURN / 8.0f;
	for (int remaining = 4; remaining > 0; --remaining)
		EXPECT_FLOAT_EQ(rearApproachSpeed(15.0f, remaining * step), 0.0f);
	EXPECT_FLOAT_EQ(rearApproachSpeed(15.0f, step / 4.0f), 7.5f);
	EXPECT_FLOAT_EQ(rearApproachSpeed(15.0f, 0.0f), 15.0f);
}

TEST(RotwkDurationTest, DurationsRoundUpToRetailLogicFrames)
{
	EXPECT_EQ(RotwkDuration::retailFrames(0), 0u);
	EXPECT_EQ(RotwkDuration::retailFrames(5), 1u);
	EXPECT_EQ(RotwkDuration::retailFrames(10), 1u);
	EXPECT_EQ(RotwkDuration::retailFrames(200), 1u);
	EXPECT_EQ(RotwkDuration::retailFrames(201), 2u);
	EXPECT_EQ(RotwkDuration::retailFrames(1500), 8u);
	EXPECT_EQ(RotwkDuration::retailFrames(1600), 8u);
}

TEST(RotwkDurationTest, EachEliteBowReloadRollSnapsInRetailFrames)
{
	const auto minimum = RotwkDuration::retailFrames(1500);
	const auto maximum = RotwkDuration::retailFrames(2000);
	ASSERT_EQ(maximum - minimum, 2u);
	EXPECT_EQ(RotwkDuration::clipReloadFrames(minimum), 6u);
	EXPECT_EQ(RotwkDuration::clipReloadFrames(minimum + 1), 9u);
	EXPECT_EQ(RotwkDuration::clipReloadFrames(maximum), 9u);
}

TEST(RotwkLocomotorRulesTest, AccelerationUsesTheDamagedSpeedWhenDamaged)
{
	RotwkLocomotorRules::Authored authored;
	authored.speedDamagedFraction = 0.5f;
	authored.accelerationFrames = 10;
	const auto resolved = RotwkLocomotorRules::resolve(authored, 2.0f, zeroFallback());
	EXPECT_FLOAT_EQ(resolved.maxSpeed, 2.0f);
	EXPECT_FLOAT_EQ(resolved.maxSpeedDamaged, 1.0f);
	EXPECT_FLOAT_EQ(resolved.acceleration, 0.2f);
	EXPECT_FLOAT_EQ(resolved.accelerationDamaged, 0.1f);
}

TEST(RotwkLocomotorRulesTest, UndamagedSpeedFallsBackToTheSetSpeed)
{
	RotwkLocomotorRules::Authored authored;
	authored.accelerationFrames = 4;
	const auto resolved = RotwkLocomotorRules::resolve(authored, 2.0f, zeroFallback());
	EXPECT_FLOAT_EQ(resolved.maxSpeedDamaged, 2.0f);
	EXPECT_FLOAT_EQ(resolved.accelerationDamaged, 0.5f);
}

TEST(RotwkLocomotorRulesTest, LiftIsAPercentOfTheBaseSpeed)
{
	RotwkLocomotorRules::Authored authored;
	authored.liftFraction = 2.0f;
	authored.liftDamagedFraction = 1.0f;
	const auto resolved = RotwkLocomotorRules::resolve(authored, 3.0f, zeroFallback());
	EXPECT_FLOAT_EQ(resolved.lift, 6.0f);
	EXPECT_FLOAT_EQ(resolved.liftDamaged, 3.0f);
}

TEST(RotwkLocomotorRulesTest, UnauthoredLiftKeepsTheTemplateValue)
{
	RotwkLocomotorRules::Resolved fallback = zeroFallback();
	fallback.lift = 0.7f;
	fallback.liftDamaged = 0.3f;
	const auto resolved = RotwkLocomotorRules::resolve(RotwkLocomotorRules::Authored(), 3.0f, fallback);
	EXPECT_FLOAT_EQ(resolved.lift, 0.7f);
	EXPECT_FLOAT_EQ(resolved.liftDamaged, 0.3f);
}

TEST(RotwkLocomotorRulesTest, UnauthoredDamagedLiftUsesAuthoredLift)
{
	RotwkLocomotorRules::Authored authored;
	authored.liftFraction = 2.0f;
	const auto resolved = RotwkLocomotorRules::resolve(authored, 3.0f, zeroFallback());
	EXPECT_FLOAT_EQ(resolved.liftDamaged, 6.0f);
}

TEST(RotwkLocomotorRulesTest, TurnTimeIsOneFullTurn)
{
	RotwkLocomotorRules::Authored authored;
	authored.turnFrames = RotwkDuration::retailFrames(1500);
	const auto resolved = RotwkLocomotorRules::resolve(authored, 2.0f, zeroFallback());
	EXPECT_FLOAT_EQ(resolved.turnRate, RotwkLocomotorRules::FULL_TURN / 8.0f);
	EXPECT_FLOAT_EQ(resolved.turnRateDamaged, resolved.turnRate);
}

TEST(RotwkLocomotorRulesTest, UnauthoredDurationsDefaultToFiveRetailFrames)
{
	const auto frames = 5u;
	const auto resolved = RotwkLocomotorRules::resolve({}, 3.0f, zeroFallback());
	EXPECT_FLOAT_EQ(resolved.turnRate, RotwkLocomotorRules::FULL_TURN / frames);
	EXPECT_FLOAT_EQ(resolved.turnRateDamaged, RotwkLocomotorRules::FULL_TURN / frames);
	EXPECT_FLOAT_EQ(resolved.acceleration, 3.0f / frames);
	EXPECT_FLOAT_EQ(resolved.accelerationDamaged, 3.0f / frames);
	EXPECT_FLOAT_EQ(resolved.braking, 3.0f / frames);
}

TEST(RotwkLocomotorRulesTest, UnauthoredBackingUpSpeedDefaultsToThreeQuarters)
{
	RotwkLocomotorRules::Authored authored;
	EXPECT_FLOAT_EQ(authored.backingUpSpeedFraction, 0.75f);
}

TEST(RotwkLocomotorRulesTest, UnauthoredAccelDecelTriggerDefaultsToHalf)
{
	RotwkLocomotorRules::Authored authored;
	EXPECT_FLOAT_EQ(authored.accelDecelTrigger, 0.5f);
}

TEST(RotwkLocomotorRulesTest, CirclingWingsKeepTheirSpeedBecauseTheyHaveNoGoalDistance)
{
	const float minSpeed = 15.0f;
	EXPECT_FLOAT_EQ(RotwkLocomotorRules::goalStepSpeed(minSpeed, RotwkLocomotorRules::NO_GOAL_DISTANCE), minSpeed);
	EXPECT_FLOAT_EQ(RotwkLocomotorRules::goalStepSpeed(minSpeed, 0.0f), 0.0f);
	EXPECT_FLOAT_EQ(RotwkLocomotorRules::goalStepSpeed(minSpeed, 4.0f), 4.0f);
	EXPECT_FLOAT_EQ(RotwkLocomotorRules::goalStepSpeed(minSpeed, 40.0f), minSpeed);
}

TEST(RotwkLocomotorRulesTest, FormationSlotCruiseKeepsMotiveForceAliveAtZeroDeltaOverSixFrames)
{
	const float cruiseSpeed = 10.0f;
	const float forwardFriction = 0.62f;
	const unsigned motiveFrames = 2u;
	float speed = cruiseSpeed;
	unsigned motiveExpires = motiveFrames;
	for (unsigned frame = 1u; frame <= 6u; ++frame)
	{
		const float delta = cruiseSpeed - speed;
		if (RotwkLocomotorRules::shouldApplyMotiveForce(delta, cruiseSpeed, true))
		{
			speed += delta;
			motiveExpires = frame + motiveFrames;
		}
		if (motiveExpires <= frame)
			speed *= 1.0f - forwardFriction;
		EXPECT_FLOAT_EQ(speed, cruiseSpeed);
	}
	EXPECT_FALSE(RotwkLocomotorRules::shouldApplyMotiveForce(0.0f, cruiseSpeed, false));
	EXPECT_FALSE(RotwkLocomotorRules::shouldApplyMotiveForce(0.0f, 0.0f, true));
}

TEST(RotwkLocomotorRulesTest, SettlingRiderThreeUnitsFromSlotLandsInOneStepWithoutTurning)
{
	const float distToSlot = 3.0f;
	const float maxSpeed = 20.0f;
	const float maxAccel = 5.0f;
	const float braking = 2.5f;
	EXPECT_FALSE(RotwkLocomotorRules::shouldRotateTowardsFormationSlot(true, distToSlot, maxAccel));
	EXPECT_TRUE(RotwkLocomotorRules::shouldRotateTowardsFormationSlot(true, maxAccel + 1.0f, maxAccel));
	EXPECT_TRUE(RotwkLocomotorRules::shouldRotateTowardsFormationSlot(false, distToSlot, maxAccel));

	float goalSpeed = maxSpeed;
	const float arrivalSpeed = std::sqrt(2.0f * braking * distToSlot);
	if (goalSpeed > arrivalSpeed)
		goalSpeed = arrivalSpeed;
	goalSpeed = RotwkLocomotorRules::goalStepSpeed(goalSpeed, distToSlot);
	EXPECT_FLOAT_EQ(goalSpeed, distToSlot);
	EXPECT_LE(goalSpeed, maxAccel);
	EXPECT_FLOAT_EQ(distToSlot - goalSpeed, 0.0f);
}

TEST(RotwkLocomotorRulesTest, SwoopContactIncludesAccelerationThroughTheLastThreeTicks)
{
	using RotwkLocomotorRules::swoopTicksToContact;
	EXPECT_EQ(swoopTicksToContact(77.2f, 25.55f, 27.0f, 25.55f), 3u);
	EXPECT_GT(swoopTicksToContact(78.2f, 25.55f, 27.0f, 25.55f), 3u);
	EXPECT_EQ(swoopTicksToContact(25.84f, 25.55f, 27.0f, 25.55f), 1u);
	EXPECT_EQ(swoopTicksToContact(25.85f, 25.55f, 27.0f, 25.55f), 2u);
	EXPECT_EQ(swoopTicksToContact(22.0f, 0.0f, 27.0f, 0.0f), 2u);
	EXPECT_EQ(swoopTicksToContact(23.0f, 0.0f, 27.0f, 0.0f), 3u);
	EXPECT_GT(swoopTicksToContact(42.0f, 0.0f, 27.0f, 0.0f), 3u);
}

TEST(RotwkLocomotorRulesTest, SwoopClimbAppliesSlopeBeforeTheSpeedCap)
{
	using RotwkLocomotorRules::swoopAcceleratedStep;
	EXPECT_FLOAT_EQ(swoopAcceleratedStep(15.3f, 26.26f, 15.3f, 0.3f), 15.3f);
	EXPECT_FLOAT_EQ(swoopAcceleratedStep(22.5f, 22.5f, 22.5f, 0.24f), 22.5f);
}

TEST(RotwkLocomotorRulesTest, SwoopAfterClimbUsesThePreviousCoveredStep)
{
	using RotwkLocomotorRules::swoopAcceleratedStep;
	EXPECT_NEAR(swoopAcceleratedStep(18.36f, 1.72f, 27.0f), 10.23f, 0.01f);
	EXPECT_NEAR(swoopAcceleratedStep(20.09f, 10.24f, 27.0f), 16.90f, 0.01f);
	EXPECT_FLOAT_EQ(swoopAcceleratedStep(21.47f, 16.92f, 27.0f), 21.47f);
	EXPECT_FLOAT_EQ(swoopAcceleratedStep(16.2f, 0.0f, 27.0f), 8.1f);
	EXPECT_NEAR(swoopAcceleratedStep(24.17f, 8.3f, 27.0f, -0.15f), 19.8f, 0.1f);
	EXPECT_NEAR(swoopAcceleratedStep(23.46f, 8.25f, 27.0f, -0.15f, true), 8.4f, 0.05f);
	EXPECT_FLOAT_EQ(swoopAcceleratedStep(0.0f, 0.0f, 0.0f), 0.0f);
}

TEST(RotwkLocomotorRulesTest, SwoopApproachCapComesFromTheSupersonicSetWhenThereIsOne)
{
	using RotwkLocomotorRules::swoopApproachMaxSpeed;
	const float perFrame = 1.0f / 5.0f;
	const float scale = 0.9f;
	EXPECT_NEAR(scale * swoopApproachMaxSpeed(true, 150.0f * perFrame, 160.0f * perFrame), 27.0f, 1e-4f);
	EXPECT_NEAR(scale * swoopApproachMaxSpeed(true, 165.0f * perFrame, 185.0f * perFrame), 29.7f, 1e-4f);
	EXPECT_NEAR(scale * swoopApproachMaxSpeed(false, 0.0f, 160.0f * perFrame), 28.8f, 1e-4f);
	EXPECT_NEAR(scale * swoopApproachMaxSpeed(true, 1.5f * 150.0f * perFrame, 160.0f * perFrame), 40.5f, 1e-4f);
}

TEST(RotwkLocomotorRulesTest, SwoopApproachBuildsUpFromSixTenthsOfTheCapByAFifthOfTheGap)
{
	using RotwkLocomotorRules::swoopApproachRawSpeed;
	using RotwkLocomotorRules::swoopApproachStep;
	const float expected[] = {16.2f, 18.36f, 20.088f, 21.4704f, 22.57632f, 23.461056f, 24.1688448f, 24.735076f,
		25.188061f, 25.550449f, 25.840359f, 26.072287f};
	float raw = 0.0f;
	for (const float value : expected)
	{
		raw = swoopApproachRawSpeed(raw, 27.0f);
		EXPECT_NEAR(raw, value, 1e-4f);
		EXPECT_NEAR(swoopApproachStep(raw, 27.0f, 0.0f, false), value, 1e-4f);
	}
	raw = swoopApproachRawSpeed(0.0f, 29.7f);
	EXPECT_NEAR(raw, 17.82f, 1e-4f);
	EXPECT_NEAR(swoopApproachRawSpeed(raw, 29.7f), 20.196f, 1e-4f);
}

TEST(RotwkLocomotorRulesTest, SwoopApproachTurnCoversFourTenthsAndKeepsTheStoredSpeed)
{
	using RotwkLocomotorRules::swoopApproachRawSpeed;
	using RotwkLocomotorRules::swoopApproachStep;
	float raw = swoopApproachRawSpeed(0.0f, 27.0f);
	EXPECT_NEAR(swoopApproachStep(raw, 27.0f, 0.0f, true), 6.48f, 1e-4f);
	raw = swoopApproachRawSpeed(raw, 27.0f);
	EXPECT_NEAR(swoopApproachStep(raw, 27.0f, 0.0f, true), 7.344f, 1e-4f);
	EXPECT_NEAR(raw, 18.36f, 1e-4f);
	EXPECT_NEAR(swoopApproachStep(raw, 27.0f, 0.0f, false), 18.36f, 1e-4f);
	EXPECT_NEAR(swoopApproachStep(24.0f, 27.0f, 20.0f, true), 20.0f, 1e-4f);
	EXPECT_NEAR(swoopApproachStep(40.0f, 27.0f, 0.0f, false), 27.0f, 1e-4f);
}

TEST(RotwkLocomotorRulesTest, CenterTurnReachesGoalCloserThanPivotWithoutOrbiting)
{
	const float pivotDistance = 16.0f;
	const float closeEnough = 2.0f;
	const float turnRate = RotwkLocomotorRules::FULL_TURN / 8.0f;
	const float stepSpeed = 3.6f;

	auto wrapAngle = [](float angle) {
		const float pi = RotwkLocomotorRules::FULL_TURN * 0.5f;
		while (angle > pi)
			angle -= RotwkLocomotorRules::FULL_TURN;
		while (angle < -pi)
			angle += RotwkLocomotorRules::FULL_TURN;
		return angle;
	};

	const float straightGoalX = 10.0f;
	ASSERT_LT(straightGoalX, pivotDistance);
	float x = 0.0f;
	float y = 0.0f;
	float heading = 0.0f;
	int ticks = 0;
	for (; ticks < 20; ++ticks)
	{
		const float dx = straightGoalX - x;
		const float dy = -y;
		const float dist = std::hypot(dx, dy);
		if (dist < closeEnough)
			break;
		const float desired = std::atan2(dy, dx);
		const float delta = RotwkLocomotorRules::centerTurnDelta(wrapAngle(desired - heading), turnRate);
		heading = wrapAngle(heading + delta);
		EXPECT_FLOAT_EQ(heading, 0.0f);
		const float advance = RotwkLocomotorRules::goalStepSpeed(stepSpeed, dist);
		x += advance * std::cos(heading);
		y += advance * std::sin(heading);
	}
	EXPECT_LT(std::hypot(straightGoalX - x, -y), closeEnough);
	EXPECT_LE(ticks, 4);

	const float angledGoalX = 7.0f;
	const float angledGoalY = 5.0f;
	ASSERT_LT(std::hypot(angledGoalX, angledGoalY), pivotDistance);
	x = 0.0f;
	y = 0.0f;
	heading = 0.0f;
	ticks = 0;
	for (; ticks < 20; ++ticks)
	{
		const float dx = angledGoalX - x;
		const float dy = angledGoalY - y;
		const float dist = std::hypot(dx, dy);
		if (dist < closeEnough)
			break;
		const float desired = std::atan2(dy, dx);
		const float delta = RotwkLocomotorRules::centerTurnDelta(wrapAngle(desired - heading), turnRate);
		heading = wrapAngle(heading + delta);
		const float advance = RotwkLocomotorRules::goalStepSpeed(stepSpeed, dist);
		x += advance * std::cos(heading);
		y += advance * std::sin(heading);
	}
	EXPECT_LT(std::hypot(angledGoalX - x, angledGoalY - y), closeEnough);
	EXPECT_LE(ticks, 5);
}

TEST(RotwkLocomotorRulesTest, OnlyAUnitThatStandsLosesTheFastTurnRadius)
{
	using RotwkLocomotorRules::usesFastTurnRadius;
	const float maxSpeed = 23.0f;
	EXPECT_FALSE(usesFastTurnRadius(9.95f, 0.0f, maxSpeed));
	EXPECT_FALSE(usesFastTurnRadius(23.0f, 0.0f, maxSpeed));
	EXPECT_TRUE(usesFastTurnRadius(23.0f, 0.1f, maxSpeed));
	EXPECT_TRUE(usesFastTurnRadius(11.5f, 5.0f, maxSpeed));
	EXPECT_FALSE(usesFastTurnRadius(0.0f, 17.25f, maxSpeed));
	EXPECT_FALSE(usesFastTurnRadius(5.75f, 5.75f, maxSpeed));
	EXPECT_TRUE(usesFastTurnRadius(11.5f, 11.5f, maxSpeed));
	EXPECT_TRUE(usesFastTurnRadius(17.25f, 17.25f, maxSpeed));
}

TEST(RotwkLocomotorRulesTest, StepAlongArcPassesMultiplePointsAndStopsAtPathEnd)
{
	const float radius = 48.0f;
	const float chordAngle = 5.78f / radius;
	float curX = radius;
	float curY = 0.0f;
	float remaining = 17.25f;
	int pointsPassed = 0;
	for (int i = 1; i <= 12 && remaining > 0.0f; ++i)
	{
		const float nextX = radius * std::cos(chordAngle * static_cast<float>(i));
		const float nextY = radius * std::sin(chordAngle * static_cast<float>(i));
		const float segLen = std::hypot(nextX - curX, nextY - curY);
		const auto step = RotwkLocomotorRules::advancePolylineSegment(curX, curY, nextX, nextY, segLen, remaining);
		curX = step.x;
		curY = step.y;
		remaining = step.remaining;
		if (!step.reachedEnd)
			++pointsPassed;
	}
	EXPECT_EQ(remaining, 0.0f);
	EXPECT_GE(pointsPassed, 2);
	const float chordDist = std::hypot(curX - radius, curY);
	EXPECT_NEAR(chordDist, 17.16f, 0.2f);

	const auto endStep = RotwkLocomotorRules::advancePolylineSegment(0.0f, 0.0f, 5.75f, 0.0f, 5.75f, 14.375f);
	EXPECT_FALSE(endStep.reachedEnd);
	EXPECT_FLOAT_EQ(endStep.x, 5.75f);
	EXPECT_FLOAT_EQ(endStep.y, 0.0f);
	EXPECT_NEAR(endStep.remaining, 8.625f, 1e-4f);
}
