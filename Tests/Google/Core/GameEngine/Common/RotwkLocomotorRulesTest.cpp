#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>
#include <vector>
#include <gtest/gtest.h>

#include "Common/HordeFormation.h"
#include "Common/RotwkDuration.h"
#include "GameLogic/BuildingReachRules.h"
#include "GameLogic/MeleeApproachRules.h"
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

TEST(RotwkLocomotorRulesTest, OnlyAFreeSingleOnAHordeGaitBrakesWithoutTheExtraStep)
{
	using RotwkLocomotorRules::brakesWithExtraStep;
	EXPECT_FALSE(brakesWithExtraStep(true, false, false));
	EXPECT_TRUE(brakesWithExtraStep(true, true, false));
	EXPECT_TRUE(brakesWithExtraStep(true, false, true));
	EXPECT_TRUE(brakesWithExtraStep(false, false, false));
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

TEST(RotwkLocomotorRulesTest, ForwardOnlyFourWheelsCenterTurn)
{
	using RotwkLocomotorRules::usesForwardOnlyFourWheelsCenterTurn;
	EXPECT_TRUE(usesForwardOnlyFourWheelsCenterTurn(true, false, false, false));
	EXPECT_FALSE(usesForwardOnlyFourWheelsCenterTurn(false, false, false, false));
	EXPECT_FALSE(usesForwardOnlyFourWheelsCenterTurn(true, true, false, false));
	EXPECT_FALSE(usesForwardOnlyFourWheelsCenterTurn(true, false, true, false));
	EXPECT_FALSE(usesForwardOnlyFourWheelsCenterTurn(true, false, false, true));
}

TEST(RotwkLocomotorRulesTest, OnlySiegeEnginesAndDragonsOnFootAimTheirWheelsFromThePivot)
{
	using namespace RotwkLocomotorRules;
	const WheelDriver ballista{.siegeEngine = true, .pivotOffset = -0.264f, .minTurnSpeedFraction = 0.1f};
	const WheelDriver dragon{.hero = true, .monster = true, .pivotOffset = 1.0f, .minTurnSpeedFraction = 1.0f};
	const WheelDriver warg{.hero = true, .monster = true, .pivotOffset = 1.0f, .minTurnSpeedFraction = 0.1f};
	const WheelDriver spider{.hero = true, .monster = true, .minTurnSpeedFraction = 0.1f};
	const WheelDriver drake{.hero = true, .monster = true, .minTurnSpeedFraction = 1.0f};
	EXPECT_TRUE(aimsWheelsFromPivot(ballista));
	EXPECT_TRUE(aimsWheelsFromPivot(dragon));
	EXPECT_FALSE(aimsWheelsFromPivot(warg));
	EXPECT_FALSE(aimsWheelsFromPivot(spider));
	EXPECT_FALSE(aimsWheelsFromPivot(drake));
	const auto with = [](WheelDriver driver, bool WheelDriver::* fact, bool value) { driver.*fact = value; return aimsWheelsFromPivot(driver); };
	for (const WheelDriver& driver : {ballista, dragon})
	{
		EXPECT_FALSE(with(driver, &WheelDriver::contained, true));
		EXPECT_FALSE(with(driver, &WheelDriver::cavalry, true));
	}
	EXPECT_FALSE(with(ballista, &WheelDriver::siegeEngine, false));
	EXPECT_FALSE(with(ballista, &WheelDriver::monster, true));
	EXPECT_FALSE(with(dragon, &WheelDriver::hero, false));
	EXPECT_FALSE(with(dragon, &WheelDriver::monster, false));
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

TEST(RotwkDurationTest, OnlySubsequentEliteBowReloadsSnapInRetailFrames)
{
	const auto minimum = RotwkDuration::retailFrames(1500);
	const auto maximum = RotwkDuration::retailFrames(2000);
	ASSERT_EQ(maximum - minimum, 2u);
	EXPECT_EQ(RotwkDuration::clipReloadFrames(minimum, true), 8u);
	EXPECT_EQ(RotwkDuration::clipReloadFrames(minimum + 1, true), 9u);
	EXPECT_EQ(RotwkDuration::clipReloadFrames(maximum, true), 10u);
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
	EXPECT_FALSE(RotwkLocomotorRules::shouldRotateTowardsFormationSlot(distToSlot, maxAccel));
	EXPECT_TRUE(RotwkLocomotorRules::shouldRotateTowardsFormationSlot(maxAccel + 1.0f, maxAccel));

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

TEST(RotwkLocomotorRulesTest, ABirdWithAMeleeWeaponAttacksInPasses)
{
	EXPECT_TRUE(RotwkLocomotorRules::attacksInPasses(true, true));
	EXPECT_TRUE(RotwkLocomotorRules::attacksInPasses(true, false));
	EXPECT_TRUE(RotwkLocomotorRules::attacksInPasses(false, true));
	EXPECT_FALSE(RotwkLocomotorRules::attacksInPasses(false, false));
	EXPECT_TRUE(RotwkLocomotorRules::strikesAtContact(false, true));
	EXPECT_FALSE(RotwkLocomotorRules::strikesAtContact(true, true));
	EXPECT_FALSE(RotwkLocomotorRules::strikesAtContact(false, false));
}

TEST(RotwkLocomotorRulesTest, ABirdLeavesTheContactOnceItsClipIsEmptyOrItsVictimIsGone)
{
	RotwkLocomotorRules::ContactClip clip;
	clip.shotFired(false);
	EXPECT_FALSE(RotwkLocomotorRules::leavesContact(clip, false, 22, 23));
	clip.shotFired(true);
	EXPECT_FALSE(RotwkLocomotorRules::leavesContact(clip, false, 23, 23));
	EXPECT_TRUE(RotwkLocomotorRules::leavesContact(clip, false, 23, 24));
	EXPECT_TRUE(RotwkLocomotorRules::leavesContact(clip, false, 23, 26));
	const RotwkLocomotorRules::ContactClip fresh;
	EXPECT_TRUE(RotwkLocomotorRules::leavesContact(fresh, true, 22, 23));
	EXPECT_TRUE(RotwkLocomotorRules::leavesContact(fresh, true, 22, 24));
	EXPECT_FALSE(RotwkLocomotorRules::leavesContact(fresh, true, 22, 44));
}

TEST(RotwkLocomotorRulesTest, AClipFinishedInAnEarlierPassDoesNotEndTheNextContact)
{
	RotwkLocomotorRules::ContactClip clip;
	clip.shotFired(true);
	EXPECT_TRUE(RotwkLocomotorRules::leavesContact(clip, false, 23, 24));
	clip.clear();
	EXPECT_FALSE(RotwkLocomotorRules::leavesContact(clip, false, 23, 44));
}

TEST(RotwkLocomotorRulesTest, OnlyABirdBornLowWithoutABodyOffsetClimbs)
{
	using RotwkLocomotorRules::climbsAfterBirth;
	EXPECT_TRUE(climbsAfterBirth(0.0f, 0.0f, 121.0f));
	EXPECT_TRUE(climbsAfterBirth(0.0f, 60.4f, 121.0f));
	EXPECT_FALSE(climbsAfterBirth(0.0f, 60.5f, 121.0f));
	EXPECT_FALSE(climbsAfterBirth(0.0f, 119.0f, 121.0f));
	EXPECT_FALSE(climbsAfterBirth(-10.0f, 0.0f, 121.0f));
}

TEST(RotwkLocomotorRulesTest, AClimbingBirdCoversNineTenthsOfTheSpeedItReaches)
{
	using RotwkLocomotorRules::nextClimbStep;
	EXPECT_FLOAT_EQ(nextClimbStep(0.0f, 24.0f, 12.0f, 4.8f, 21.6f, 0.0f), 10.8f);
	EXPECT_FLOAT_EQ(nextClimbStep(10.8f, 24.0f, 12.0f, 4.8f, 21.6f, 0.0f), 20.52f);
	EXPECT_FLOAT_EQ(nextClimbStep(20.52f, 24.0f, 12.0f, 4.8f, 21.6f, 0.0f), 21.6f);
	EXPECT_FLOAT_EQ(nextClimbStep(10.8f, 24.0f, 12.0f, 4.8f, 21.6f, 1.0f), 12.312f);
	EXPECT_FLOAT_EQ(nextClimbStep(10.8f, 24.0f, 12.0f, 4.8f, 21.6f, 2.5f), 0.0f);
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
	const float expected[] = {16.2f, 18.36f, 20.088f, 21.4704f, 22.57632f, 23.461056f, 24.1688448f, 24.735076f,
		25.188061f, 25.550449f, 25.840359f, 26.072287f};
	float raw = 0.0f;
	for (const float value : expected)
	{
		raw = swoopApproachRawSpeed(raw, 27.0f);
		EXPECT_NEAR(raw, value, 1e-4f);
	}
	raw = swoopApproachRawSpeed(0.0f, 29.7f);
	EXPECT_NEAR(raw, 17.82f, 1e-4f);
	EXPECT_NEAR(swoopApproachRawSpeed(raw, 29.7f), 20.196f, 1e-4f);
}

TEST(RotwkLocomotorRulesTest, SwoopFromRestUsesTheCompleteLawWithFirstTickTurnLoss)
{
	using RotwkLocomotorRules::swoopAcceleratedStep;
	using RotwkLocomotorRules::swoopApproachRawSpeed;
	float raw = 0.0f;
	float step = 0.0f;
	const float hovering[] = {3.24f, 11.16288f, 17.5186f, 21.4704f};
	for (unsigned i = 0; i < 4; ++i)
	{
		raw = swoopApproachRawSpeed(raw, 27.0f);
		step = swoopAcceleratedStep(raw, step, 27.0f, 0.0f, i == 0);
		EXPECT_NEAR(step, hovering[i], 0.01f);
	}
	raw = 0.0f;
	step = 0.0f;
	const float closeTurn[] = {3.14f, 4.31f, 5.02f, 5.56f, 6.00f, 6.37f, 17.01f, 24.74f};
	for (unsigned i = 0; i < 8; ++i)
	{
		raw = swoopApproachRawSpeed(raw, 27.0f);
		step = swoopAcceleratedStep(raw, step, 27.0f, 0.03f, i < 6);
		EXPECT_NEAR(step, closeTurn[i], 0.02f);
	}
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

TEST(RotwkLocomotorRulesTest, WheeledDiscreteBrakingMatchesGolfimbulAndRamSteps)
{
	auto runStep = [](float& remaining, float& speed, bool& coast, float cruise, float accel, float brake) {
		const float steps = std::ceil(speed / brake);
		const bool slow = RotwkLocomotorRules::shouldBrakeFootMove(remaining, speed, brake, steps);
		const float desired = MeleeApproachRules::chargeStepSpeed(speed, cruise, brake, slow, coast);
		if (slow)
			coast = true;
		const float steered = speed + std::clamp(desired - speed, -brake, accel);
		const float advance = std::min(remaining, steered);
		remaining -= advance;
		speed = advance;
		return advance;
	};

	const auto checkApproach = [&](float distance, const std::vector<float>& expected) {
		float velocity = 8.0f;
		bool coasting = false;
		for (float step : expected)
			EXPECT_NEAR(runStep(distance, velocity, coasting, 8.0f, 1.6f, 1.6f), step, 0.001f);
		EXPECT_NEAR(distance, 0.0f, 0.001f);
	};
	checkApproach(36.5f, {8.0f, 6.4f, 4.8f, 4.8f, 3.2f, 3.2f, 1.6f, 1.6f, 1.6f, 1.3f});
	checkApproach(30.4f, {6.4f, 6.4f, 4.8f, 3.2f, 3.2f, 1.6f, 1.6f, 1.6f, 1.6f});

	float remaining = 90.0f;
	float speed = 20.0f;
	bool coast = false;
	EXPECT_FLOAT_EQ(runStep(remaining, speed, coast, 20.0f, 2.5f, 4.0f), 20.0f);
	EXPECT_FLOAT_EQ(remaining, 70.0f);
	EXPECT_FALSE(coast);

	const std::vector<float> golfimbulExpected = {16.0f, 12.0f, 12.0f, 8.0f, 8.0f, 4.0f, 4.0f, 4.0f, 2.0f};
	std::vector<float> golfimbulActual;
	while (remaining > 0.0f && golfimbulActual.size() < 20)
		golfimbulActual.push_back(runStep(remaining, speed, coast, 20.0f, 2.5f, 4.0f));
	ASSERT_EQ(golfimbulActual.size(), golfimbulExpected.size());
	for (size_t i = 0; i < golfimbulExpected.size(); ++i)
		EXPECT_FLOAT_EQ(golfimbulActual[i], golfimbulExpected[i]);
	EXPECT_FLOAT_EQ(remaining, 0.0f);

	remaining = 30.0f;
	speed = 9.0f;
	coast = false;
	EXPECT_FLOAT_EQ(runStep(remaining, speed, coast, 9.0f, 3.0f, 3.0f), 9.0f);
	EXPECT_FLOAT_EQ(remaining, 21.0f);
	EXPECT_FALSE(coast);

	const std::vector<float> ramLeg1Expected = {6.0f, 3.0f, 3.0f, 3.0f, 3.0f, 3.0f};
	std::vector<float> ramLeg1Actual;
	while (remaining > 0.0f && ramLeg1Actual.size() < 20)
		ramLeg1Actual.push_back(runStep(remaining, speed, coast, 9.0f, 3.0f, 3.0f));
	ASSERT_EQ(ramLeg1Actual.size(), ramLeg1Expected.size());
	for (size_t i = 0; i < ramLeg1Expected.size(); ++i)
		EXPECT_FLOAT_EQ(ramLeg1Actual[i], ramLeg1Expected[i]);
	EXPECT_FLOAT_EQ(remaining, 0.0f);

	remaining = 20.0f;
	speed = 9.0f;
	coast = false;
	const std::vector<float> ramLeg2Expected = {6.0f, 3.0f, 3.0f, 3.0f, 3.0f, 2.0f};
	std::vector<float> ramLeg2Actual;
	while (remaining > 0.0f && ramLeg2Actual.size() < 20)
		ramLeg2Actual.push_back(runStep(remaining, speed, coast, 9.0f, 3.0f, 3.0f));
	ASSERT_EQ(ramLeg2Actual.size(), ramLeg2Expected.size());
	for (size_t i = 0; i < ramLeg2Expected.size(); ++i)
		EXPECT_FLOAT_EQ(ramLeg2Actual[i], ramLeg2Expected[i]);
	EXPECT_FLOAT_EQ(remaining, 0.0f);
}

TEST(RotwkLocomotorRulesTest, CoastBitHoldsSpeedAt42And12UntilClearedByFreshOrder)
{
	const float remaining = 42.0f;
	const float speed = 12.0f;
	const float cruise = 20.0f;
	const float accel = 2.5f;
	const float brake = 4.0f;
	const float steps = std::ceil(speed / brake);
	const bool slow = RotwkLocomotorRules::shouldBrakeFootMove(remaining, speed, brake, steps);
	EXPECT_FALSE(slow);

	const float coastDesired = MeleeApproachRules::chargeStepSpeed(speed, cruise, brake, slow, true);
	const float coastSteered = speed + std::clamp(coastDesired - speed, -brake, accel);
	EXPECT_FLOAT_EQ(coastSteered, 12.0f);

	const float freshOrderDesired = MeleeApproachRules::chargeStepSpeed(speed, cruise, brake, slow, false);
	const float freshOrderSteered = speed + std::clamp(freshOrderDesired - speed, -brake, accel);
	EXPECT_FLOAT_EQ(freshOrderSteered, 14.5f);
}

TEST(RotwkLocomotorRulesTest, AMeleeAttackApproachOnFootBrakesTowardItsGoalCell)
{
	using RotwkLocomotorRules::DiscreteFinalBrakingState;
	using RotwkLocomotorRules::usesDiscreteFinalBraking;

	DiscreteFinalBrakingState state;
	state.isTwoLegs = true;
	state.normalSet = true;
	state.braking = 4.0f;
	state.hasGoalObject = true;
	state.hasPath = true;
	state.groundMovement = true;
	state.groundLayer = true;
	state.finalNodeMatchesGoal = true;
	state.linePassable = true;
	EXPECT_FALSE(usesDiscreteFinalBraking(state));

	state.meleeAttackApproach = true;
	EXPECT_TRUE(usesDiscreteFinalBraking(state));

	state.chargeApproach = true;
	EXPECT_FALSE(usesDiscreteFinalBraking(state));
}

TEST(RotwkLocomotorRulesTest, DiscreteFinalBrakingGuardsMatchSharedRule)
{
	using RotwkLocomotorRules::DiscreteFinalBrakingState;
	using RotwkLocomotorRules::usesDiscreteFinalBraking;

	auto baseWheels = []() {
		DiscreteFinalBrakingState s;
		s.isFourWheels = true;
		s.normalSet = true;
		s.braking = 4.0f;
		s.moveToState = true;
		s.hasPath = true;
		s.groundMovement = true;
		s.groundLayer = true;
		s.finalNodeMatchesGoal = true;
		s.linePassable = true;
		return s;
	};

	struct GuardCase
	{
		const char* name;
		DiscreteFinalBrakingState state;
		bool expected;
	};

	DiscreteFinalBrakingState legsNormal = baseWheels();
	legsNormal.isFourWheels = false;
	legsNormal.isTwoLegs = true;

	DiscreteFinalBrakingState legsMounted = legsNormal;
	legsMounted.normalSet = false;
	legsMounted.mountedSet = true;

	DiscreteFinalBrakingState wheelsMounted = baseWheels();
	wheelsMounted.normalSet = false;
	wheelsMounted.mountedSet = true;

	DiscreteFinalBrakingState legsExitPath = legsNormal;
	legsExitPath.moveToState = false;
	legsExitPath.exitProductionPathState = true;

	DiscreteFinalBrakingState wheelsExitPath = baseWheels();
	wheelsExitPath.moveToState = false;
	wheelsExitPath.exitProductionPathState = true;

	auto mutated = [&](auto fn) {
		DiscreteFinalBrakingState s = baseWheels();
		fn(s);
		return s;
	};

	const GuardCase cases[] = {
		{"legs_normal", legsNormal, true},
		{"wheels_normal", baseWheels(), true},
		{"wheels_mounted", wheelsMounted, true},
		{"legs_exit_production_path", legsExitPath, true},
		{"wheels_exit_production_path", wheelsExitPath, true},
		{"legs_mounted_rejected", legsMounted, false},
		{"reverse_wheels", mutated([](auto& s) { s.canMoveBackward = true; }), false},
		{"other_appearance", mutated([](auto& s) { s.isFourWheels = false; }), false},
		{"other_set", mutated([](auto& s) { s.normalSet = false; }), false},
		{"charge", mutated([](auto& s) { s.chargeApproach = true; }), false},
		{"no_slow_down", mutated([](auto& s) { s.noSlowDown = true; }), false},
		{"positive_min_speed", mutated([](auto& s) { s.minSpeed = 1.0f; }), false},
		{"zero_braking", mutated([](auto& s) { s.braking = 0.0f; }), false},
		{"contained", mutated([](auto& s) { s.contained = true; }), false},
		{"non_move_state", mutated([](auto& s) { s.moveToState = false; }), false},
		{"goal_object", mutated([](auto& s) { s.hasGoalObject = true; }), false},
		{"no_path", mutated([](auto& s) { s.hasPath = false; }), false},
		{"waiting_for_path", mutated([](auto& s) { s.waitingForPath = true; }), false},
		{"blocked_and_stuck", mutated([](auto& s) { s.blockedAndStuck = true; }), false},
		{"non_ground_movement", mutated([](auto& s) { s.groundMovement = false; }), false},
		{"non_ground_layer", mutated([](auto& s) { s.groundLayer = false; }), false},
		{"in_formation", mutated([](auto& s) { s.inFormation = true; }), false},
		{"wheeled_horde", mutated([](auto& s) { s.isHorde = true; }), true},
		{"formation_locomotor", mutated([](auto& s) { s.isHorde = true; s.isFourWheels = false; }), false},
		{"horde_member", mutated([](auto& s) { s.hasHordeAnchor = true; }), false},
		{"passing_point", mutated([](auto& s) { s.finalNodeMatchesGoal = false; }), false},
		{"impassable_line", mutated([](auto& s) { s.linePassable = false; }), false},
	};

	for (const auto& c : cases)
		EXPECT_EQ(usesDiscreteFinalBraking(c.state), c.expected) << c.name;
}

TEST(RotwkLocomotorRulesTest, CavalryHordePlainMoveUsesDiscreteFinalBraking)
{
	auto runStep = [](float& remaining, float& speed, bool& coast, float requested, float accel, float brake) {
		const float steps = std::ceil(speed / brake);
		const bool slow = RotwkLocomotorRules::shouldBrakeFootMove(remaining, speed, brake, steps);
		float goal = MeleeApproachRules::chargeStepSpeed(speed, requested, brake, slow, coast);
		if (slow)
			coast = true;
		goal = std::min(goal, std::max(0.0f, remaining));
		const float delta = goal - speed;
		const float limit = goal > speed ? accel : brake;
		const float step = speed + std::clamp(delta, -limit, limit);
		speed = step;
		remaining = std::max(0.0f, remaining - step);
		return step;
	};

	float remaining = 72.0031f;
	float speed = 12.0f;
	bool coast = false;
	EXPECT_FLOAT_EQ(runStep(remaining, speed, coast, 20.0f, 5.0f, 2.5f), 17.0f);
	EXPECT_FALSE(coast);
	EXPECT_FLOAT_EQ(runStep(remaining, speed, coast, 20.0f, 5.0f, 2.5f), 14.5f);
	EXPECT_TRUE(coast);

	auto peakAfterPace = [&](float pace, float vMax, float accel, float brake, float dist) {
		float r = dist - pace;
		float s = pace;
		bool c = false;
		float peak = s;
		for (int i = 0; i < 12 && r > 0.0f; ++i)
			peak = std::max(peak, runStep(r, s, c, vMax, accel, brake));
		return peak;
	};
	EXPECT_NEAR(peakAfterPace(2.2f, 22.0f, 5.5f, 2.75f, 100.0f), 18.7f, 1e-4f);
	EXPECT_NEAR(peakAfterPace(1.8f, 18.0f, 4.5f, 2.25f, 100.0f), 15.3f, 1e-4f);
	EXPECT_NEAR(peakAfterPace(2.1f, 21.0f, 5.25f, 2.625f, 100.0f), 17.85f, 1e-4f);

	RotwkLocomotorRules::HordeAnchorDiscreteBrakingState base{};
	base.isHordeAppearance = true;
	base.plainDestination = true;
	base.finalPathSegment = true;
	base.normalSet = true;
	base.braking = 2.5f;
	EXPECT_TRUE(RotwkLocomotorRules::usesHordeAnchorDiscreteBraking(base));

	auto check = [&](auto fn, bool expected, const char* label) {
		auto s = base;
		fn(s);
		EXPECT_EQ(RotwkLocomotorRules::usesHordeAnchorDiscreteBraking(s), expected) << label;
	};
	check([](auto& s) { s.finalPathSegment = false; }, false, "intermediate_point");
	check([](auto& s) { s.plainDestination = false; }, false, "non_plain_order");
	check([](auto& s) { s.charging = true; }, false, "horde_charging");
	check([](auto& s) { s.chargeApproach = true; }, false, "charge_approach");
	check([](auto& s) { s.formationSlot = true; }, false, "formation_slot");
	check([](auto& s) { s.backing = true; }, false, "backing");
	check([](auto& s) { s.noSlowDown = true; }, false, "no_slow_down");
	check([](auto& s) { s.normalSet = false; }, false, "non_normal_set");
	check([](auto& s) { s.braking = 0.0f; }, false, "zero_braking");

	const float b55 = 11.0f / 3.0f;
	float r55 = 33.0002f;
	float s55 = 11.0f;
	bool c55 = false;
	EXPECT_NEAR(runStep(r55, s55, c55, 11.0f, b55, b55), 22.0f / 3.0f, 1e-4f);
	EXPECT_TRUE(c55);

	r55 = 19.333f;
	s55 = 22.0f / 3.0f;
	c55 = true;
	EXPECT_NEAR(runStep(r55, s55, c55, 11.0f, b55, b55), 22.0f / 3.0f, 1e-4f);
	EXPECT_NEAR(runStep(r55, s55, c55, 11.0f, b55, b55), 11.0f / 3.0f, 1e-4f);

	float rPartial = 1.0f;
	float sPartial = b55;
	bool cPartial = true;
	EXPECT_FLOAT_EQ(runStep(rPartial, sPartial, cPartial, 11.0f, b55, b55), 1.0f);

	const float b65 = 13.0f / 3.0f;
	float r65 = 40.0f;
	float s65 = 13.0f;
	bool c65 = false;
	EXPECT_NEAR(runStep(r65, s65, c65, 13.0f, b65, b65), 26.0f / 3.0f, 1e-4f);
	EXPECT_TRUE(c65);

	float rInf = 100.0f;
	float sInf = 0.0f;
	bool cInf = false;
	EXPECT_FLOAT_EQ(runStep(rInf, sInf, cInf, 15.0f, 5.0f, 5.0f), 5.0f);
	EXPECT_FLOAT_EQ(runStep(rInf, sInf, cInf, 15.0f, 5.0f, 5.0f), 10.0f);
	EXPECT_FLOAT_EQ(runStep(rInf, sInf, cInf, 15.0f, 5.0f, 5.0f), 15.0f);
}

TEST(RotwkLocomotorRulesTest, IndependentInfantryMeleeAttackUsesRetailFootSteering)
{
	using RotwkLocomotorRules::RetailFootSteeringState;
	using RotwkLocomotorRules::usesRetailFootSteering;

	RetailFootSteeringState infantryAttack{};
	infantryAttack.isInfantry = true;
	infantryAttack.hasGoalObject = true;
	infantryAttack.attackObjectState = true;
	infantryAttack.groundLayer = true;
	infantryAttack.groundMovement = true;
	infantryAttack.liveMeleeVictim = true;
	EXPECT_TRUE(usesRetailFootSteering(infantryAttack));
	RetailFootSteeringState walkingHorde{};
	walkingHorde.isHorde = true;
	walkingHorde.plainMoveState = true;
	EXPECT_TRUE(usesRetailFootSteering(walkingHorde));

	auto check = [&](auto fn, bool expected, const char* label) {
		auto s = infantryAttack;
		fn(s);
		EXPECT_EQ(usesRetailFootSteering(s), expected) << label;
	};
	check([](auto& s) { s.contained = true; }, false, "contained");
	check([](auto& s) { s.isInfantry = false; }, false, "non_infantry");
	check([](auto& s) { s.isHorde = true; }, false, "horde_anchor");
	check([](auto& s) { s.hasHordeAnchor = true; }, false, "horde_member");
	check([](auto& s) { s.inFormation = true; }, false, "in_formation");
	check([](auto& s) { s.attackObjectState = false; }, false, "non_attack_state");
	check([](auto& s) { s.groundLayer = false; }, false, "non_ground_layer");
	check([](auto& s) { s.groundMovement = false; }, false, "non_ground_movement");
	check([](auto& s) { s.liveMeleeVictim = false; }, false, "no_live_melee_victim");

	RetailFootSteeringState hero{};
	hero.isHero = true;
	EXPECT_TRUE(usesRetailFootSteering(hero));

	RetailFootSteeringState plainMove{};
	plainMove.plainMoveState = true;
	EXPECT_TRUE(usesRetailFootSteering(plainMove));
	plainMove.hasGoalObject = true;
	EXPECT_FALSE(usesRetailFootSteering(plainMove));
}

TEST(RotwkLocomotorRulesTest, FirstAndLaterLegsHoldHeadingFromRestOnTheDominantAxis)
{
	using RotwkLocomotorRules::holdFirstStepHeading;
	for (float start : {510.0f, 512.0f, 515.0f, 2045.0f, 2048.0f, 2051.0f})
	{
		const bool hold = start != 510.0f && start != 2051.0f;
		for (float step : {-100.0f, 100.0f})
		{
			EXPECT_EQ(holdFirstStepHeading(0, start, 3000, step, 10), hold);
			EXPECT_EQ(holdFirstStepHeading(0, 3000, start, 10, step), hold);
			EXPECT_FALSE(holdFirstStepHeading(2.5f, start, 3000, step, 10));
			EXPECT_FALSE(holdFirstStepHeading(8, 3000, start, 10, step));
		}
	}
	EXPECT_TRUE(holdFirstStepHeading(0, 1000, 1000, 100, 0));
	EXPECT_TRUE(holdFirstStepHeading(0, 1000, 3000, -100, 100));
}

TEST(RotwkLocomotorRulesTest, ASlantedWayHoldsTheFirstStepOfARestingCavalryHorde)
{
	using RotwkLocomotorRules::holdFirstStepHeading;
	using RotwkLocomotorRules::holdSlantedFirstStepHeading;
	EXPECT_TRUE(holdSlantedFirstStepHeading(0.0f, 59.0f, 100.0f));
	EXPECT_TRUE(holdSlantedFirstStepHeading(0.0f, -100.0f, 59.0f));
	EXPECT_TRUE(holdSlantedFirstStepHeading(0.0f, 2.3f, 100.0f));
	EXPECT_FALSE(holdSlantedFirstStepHeading(0.0f, 1.9f, 100.0f));
	EXPECT_FALSE(holdSlantedFirstStepHeading(0.0f, 0.0f, 100.0f));
	EXPECT_FALSE(holdSlantedFirstStepHeading(0.0f, 0.0f, 0.0f));
	EXPECT_FALSE(holdSlantedFirstStepHeading(2.5f, 59.0f, 100.0f));
	EXPECT_FALSE(holdFirstStepHeading(0.0f, 750.0f, 2300.0f, 59.0f, 100.0f));
}

TEST(RotwkLocomotorRulesTest, AStalledCavalryHordeHoldsItsHeadingOnASlantForOneFrameOnly)
{
	using RotwkLocomotorRules::mayHoldOnSlant;
	EXPECT_FALSE(mayHoldOnSlant(false, true));
	constexpr unsigned int ORDER = 91;
	float turn = 1.038f;
	RotwkLocomotorRules::MarchStart march;
	unsigned int wake = 0;
	unsigned int ridersTurn = 0;
	for (unsigned int frame = ORDER; frame < ORDER + 20; ++frame)
	{
		const bool held = mayHoldOnSlant(true, march.takeStep()) &&
			RotwkLocomotorRules::holdSlantedFirstStepHeading(0.0f, 354.0f, 600.0f);
		EXPECT_TRUE(frame != ORDER || held);
		wake = HordeLayout::cavalryRiderWakeFrame(frame, turn, held);
		if (!held)
			turn = 0.0f;
		if (!ridersTurn && HordeLayout::riderWake(frame, wake) != HordeLayout::RiderWake::Sleep)
			ridersTurn = frame;
	}
	EXPECT_EQ(ridersTurn, ORDER + 1);
	EXPECT_EQ(wake, 0u);
}

TEST(RotwkLocomotorRulesTest, AStalledCavalryHordeTurnsAfterOneHeldUpdateOnAShallowWay)
{
	constexpr float START = 2300.0f;
	constexpr float TURN_RATE = 0.1f;
	float turn = 0.4636f;
	unsigned int wake = 0;
	int heldUpdates = 0;
	RotwkLocomotorRules::MarchStart march;
	for (unsigned int frame = 91; frame < 131; ++frame)
	{
		const bool held = RotwkLocomotorRules::holdFirstStepHeading(0.0f, START, START, 100.0f, 50.0f) ||
			(RotwkLocomotorRules::mayHoldOnSlant(true, march.takeStep()) &&
				RotwkLocomotorRules::holdSlantedFirstStepHeading(0.0f, 100.0f, 50.0f));
		EXPECT_EQ(held, frame == 91);
		heldUpdates += held ? 1 : 0;
		wake = HordeLayout::cavalryRiderWakeFrame(frame, turn, held);
		if (!held)
			turn = std::max(0.0f, turn - TURN_RATE);
	}
	EXPECT_EQ(heldUpdates, 1);
	EXPECT_EQ(turn, 0.0f);
	EXPECT_EQ(wake, 0u);
}

TEST(RotwkLocomotorRulesTest, EveryNewMarchHoldsItsFirstStepAgain)
{
	RotwkLocomotorRules::MarchStart march;
	EXPECT_TRUE(march.takeStep());
	EXPECT_FALSE(march.takeStep());
	march.begin();
	EXPECT_TRUE(march.takeStep());
	EXPECT_FALSE(march.takeStep());
}

TEST(RotwkLocomotorRulesTest, ARestingCavalryHordeTakesAnEighthForItsFirstStepIntoATurnAndCreepsAfterwards)
{
	using RotwkLocomotorRules::cavalryCreepShare;
	EXPECT_FLOAT_EQ(20.0f * cavalryCreepShare(true, true, false), 2.5f);
	EXPECT_FLOAT_EQ(20.0f * cavalryCreepShare(true, false, false), 2.0f);
	EXPECT_FLOAT_EQ(17.0f * cavalryCreepShare(true, true, false), 2.125f);
	EXPECT_FLOAT_EQ(18.0f * cavalryCreepShare(true, true, false), 2.25f);
	EXPECT_FLOAT_EQ(20.0f * cavalryCreepShare(true, true, true), 2.0f);
	EXPECT_FLOAT_EQ(20.0f * cavalryCreepShare(false, true, false), 2.0f);
}

TEST(RotwkLocomotorRulesTest, ReformTurnsTakePrecedenceOverFirstStepHeading)
{
	using RotwkLocomotorRules::hordeReformsForTurn;
	EXPECT_TRUE(hordeReformsForTurn(105, 100, 200));
	EXPECT_TRUE(hordeReformsForTurn(-90, 45, 200));
	EXPECT_FALSE(hordeReformsForTurn(90, 100, 200));
	EXPECT_FALSE(hordeReformsForTurn(100, 100, 200));
}

TEST(RotwkLocomotorRulesTest, HugeWalkerKeepsTheStepOnTheGoalLineDuringATurn)
{
	using RotwkLocomotorRules::hugeWalkerStep;
	float speed = 0.0f;
	for (float length : {8.0f, 0.8f, 0.8f, 0.8f, 1.8f, 4.9f, 8.0f})
	{
		const auto left = hugeWalkerStep(0.0f, 200.0f, 200.0f, speed, length, 8.0f, 8.0f);
		const auto reverse = hugeWalkerStep(-200.0f, 0.0f, 200.0f, speed, length, 8.0f, 8.0f);
		const auto straight = hugeWalkerStep(200.0f, 0.0f, 200.0f, speed, length, 8.0f, 8.0f);
		EXPECT_FLOAT_EQ(left.x, 0.0f);
		EXPECT_NEAR(left.y, length, 0.00001f);
		EXPECT_NEAR(reverse.x, -length, 0.00001f);
		EXPECT_FLOAT_EQ(reverse.y, 0.0f);
		EXPECT_NEAR(straight.x, length, 0.00001f);
		EXPECT_FLOAT_EQ(straight.y, 0.0f);
		speed = length;
	}
}

TEST(RotwkLocomotorRulesTest, HugeWalkerLimitsAccelerationBrakingAndFinalStep)
{
	using RotwkLocomotorRules::hugeWalkerStep;
	EXPECT_FLOAT_EQ(hugeWalkerStep(0, 20, 20, 0, 8, 2, 1).y, 2);
	EXPECT_FLOAT_EQ(hugeWalkerStep(0, 20, 20, 8, 1, 2, 3).y, 5);
	const auto last = hugeWalkerStep(3, 4, 5, 8, 8, 2, 3);
	EXPECT_FLOAT_EQ(last.x, 3);
	EXPECT_FLOAT_EQ(last.y, 4);
	const auto arrived = hugeWalkerStep(0, 0, 0, 8, 8, 2, 3);
	EXPECT_FLOAT_EQ(arrived.x, 0);
	EXPECT_FLOAT_EQ(arrived.y, 0);
}

TEST(RotwkLocomotorRulesTest, HugeWalkerCarriesItsStepOnlyThroughARoundedCorner)
{
	using namespace RotwkLocomotorRules;
	const float step = walkerStepLength(7.0f, 7.1f, 40.0f, 40.0f);
	EXPECT_FLOAT_EQ(step, 7.1f);
	EXPECT_TRUE(carriesStepThroughCorner(true, step, 5.2f));
	EXPECT_TRUE(carriesStepThroughCorner(true, step, 2.6f));
	EXPECT_FALSE(carriesStepThroughCorner(true, step, 20.0f));
	EXPECT_FALSE(carriesStepThroughCorner(true, step, 0.0f));
	EXPECT_FALSE(carriesStepThroughCorner(false, step, 5.2f));
}

TEST(RotwkLocomotorRulesTest, RangedApproachBrakesOnlyOnTheFinalSegmentToItsLiveVictim)
{
	using namespace RotwkLocomotorRules;
	DiscreteFinalBrakingState state;
	state.isFourWheels = true;
	state.normalSet = true;
	state.braking = 1.6f;
	state.hasGoalObject = true;
	state.hasPath = true;
	state.groundMovement = true;
	state.groundLayer = true;
	state.finalNodeMatchesGoal = true;
	state.linePassable = true;
	EXPECT_FALSE(usesDiscreteFinalBraking(state));
	state.rangedAttackApproach = true;
	EXPECT_TRUE(usesDiscreteFinalBraking(state));
	state.finalNodeMatchesGoal = false;
	EXPECT_FALSE(usesDiscreteFinalBraking(state));
	state.finalNodeMatchesGoal = true;
	state.linePassable = false;
	EXPECT_FALSE(usesDiscreteFinalBraking(state));
	state.linePassable = true;
	state.canMoveBackward = true;
	EXPECT_FALSE(usesDiscreteFinalBraking(state));
	state.canMoveBackward = false;
	state.isFourWheels = false;
	state.isTwoLegs = true;
	EXPECT_TRUE(usesDiscreteFinalBraking(state));
	state.inFormation = true;
	EXPECT_FALSE(usesDiscreteFinalBraking(state));

	RetailFootSteeringState bow;
	bow.isInfantry = true;
	bow.attackObjectState = true;
	bow.groundLayer = true;
	bow.groundMovement = true;
	bow.hasGoalObject = true;
	EXPECT_FALSE(usesRetailFootSteering(bow));
	bow.rangedAttackApproach = true;
	EXPECT_TRUE(usesRetailFootSteering(bow));
	bow.hasHordeAnchor = true;
	EXPECT_FALSE(usesRetailFootSteering(bow));
}

TEST(RotwkLocomotorRulesTest, LegsUseTheSignedVelocityAlongTheirHeading)
{
	using RotwkLocomotorRules::forwardLegSpeed;
	EXPECT_FLOAT_EQ(forwardLegSpeed(6.0f, 8.0f, 0.6f, 0.8f), 10.0f);
	EXPECT_FLOAT_EQ(forwardLegSpeed(-6.0f, -8.0f, 0.6f, 0.8f), -10.0f);
	EXPECT_FLOAT_EQ(forwardLegSpeed(8.0f, -6.0f, 0.6f, 0.8f), 0.0f);
	EXPECT_FLOAT_EQ(forwardLegSpeed(10.0f, 0.0f, 1.0f, 0.0f), 10.0f);
}

TEST(RotwkLocomotorRulesTest, WheeledStartsUseTheHeadingBeforeTheTurn)
{
	using namespace RotwkLocomotorRules;
	const auto step = [](float angle, float speed) {
		const float desired = mountedTurnSpeed(20.0f, angle * FULL_TURN / 360.0f, speed <= 2.5f, false, 0.0f);
		return std::max(0.1f, std::min(speed + 2.5f, desired));
	};
	EXPECT_FLOAT_EQ(step(76.1f, 0), 0.1f);
	EXPECT_FLOAT_EQ(step(31.1f, 0), 0.1f);
	EXPECT_FLOAT_EQ(step(31.8f, 0), 0.1f);
	EXPECT_FLOAT_EQ(step(0, 0), 2.5f);
	EXPECT_FLOAT_EQ(mountedTurnSpeed(20.0f, FULL_TURN / 16.0f, false, false, 0.0f), 10.0f);
}

TEST(RotwkLocomotorRulesTest, ContainedRidersStartWithTheRemainingTurn)
{
	using namespace RotwkLocomotorRules;
	const auto step = [](float angle, float speed, bool contained) {
		const float remaining = std::max(0.0f, angle - 45.0f);
		const float desired = mountedTurnSpeed(21.0f, angle * FULL_TURN / 360.0f, speed <= 5.25f,
			contained, remaining * FULL_TURN / 360.0f);
		return speed + std::clamp(desired - speed, -2.625f, 5.25f);
	};
	for (float angle : {18.5f, 43.9f, 45.0f})
		EXPECT_FLOAT_EQ(step(angle, 0.0f, true), 5.25f);
	for (float angle : {23.7f, 31.0f, 46.0f, 58.2f})
		EXPECT_GE(step(angle, 5.25f, true), 5.25f);
	EXPECT_FLOAT_EQ(step(45.0f, 0.0f, false), 0.0f);
	EXPECT_FLOAT_EQ(step(31.0f, 5.25f, false), 2.625f);
	EXPECT_FLOAT_EQ(step(90.0f, 0.0f, true), 0.0f);
}

TEST(RotwkLocomotorRulesTest, IndependentMountRetainsSpeedOnlyDuringAContinuingMove)
{
	using namespace RotwkLocomotorRules;
	EXPECT_TRUE(usesMountedPause(true, false, false, true));
	EXPECT_FALSE(usesMountedPause(false, false, false, true));
	EXPECT_FALSE(usesMountedPause(true, true, false, true));
	EXPECT_FALSE(usesMountedPause(true, false, true, true));
	EXPECT_FALSE(usesMountedPause(true, false, false, false));
	EXPECT_FLOAT_EQ(mountedPauseSpeed(12.5f, false, false), 0.0f);
	EXPECT_FLOAT_EQ(mountedPauseSpeed(12.5f, false, true), 12.5f);
	const float held = mountedPauseSpeed(4.0f, true, false);
	EXPECT_FLOAT_EQ(mountedPauseSpeed(held, true, false), 4.0f);
	EXPECT_FLOAT_EQ(held + 2.5f, 6.5f);
	const float desired = mountedTurnSpeed(20.0f, 42.73041f * FULL_TURN / 360.0f, held <= 2.5f, false, 0.0f);
	EXPECT_NEAR(held + std::clamp(desired - held, -4.0f, 2.5f), 1.0089f, 0.0003f);
}

TEST(RotwkLocomotorRulesTest, MountedDestinationBrakingCompletesBeforeTheGoalEnds)
{
	using namespace RotwkLocomotorRules;
	float speed = 20.0f;
	for (float expected : {16.0f, 12.0f, 8.0f, 4.0f, 4.0f})
	{
		speed = MeleeApproachRules::chargeStepSpeed(speed, 20.0f, 4.0f, true, false);
		EXPECT_FLOAT_EQ(speed, expected);
	}
	EXPECT_FLOAT_EQ(mountedPauseSpeed(speed, false, false), 0.0f);
}

TEST(RotwkLocomotorRules, BowWalkBrakesOnlyOnTheFinalSegment)
{
	RotwkLocomotorRules::HordeAnchorDiscreteBrakingState state{};
	state.isHordeAppearance = state.normalSet = state.finalPathSegment = true;
	state.braking = 10.f / 3.f;
	EXPECT_FALSE(RotwkLocomotorRules::usesHordeAnchorDiscreteBraking(state));
	state.bowApproach = true;
	ASSERT_TRUE(RotwkLocomotorRules::usesHordeAnchorDiscreteBraking(state));
	const auto check = [&](float left, std::vector<float> tail) {
		std::vector<float> steps;
		float speed = 0;
		bool coast = false;
		while (left > 0 && steps.size() < 100)
		{
			const bool slow = RotwkLocomotorRules::shouldBrakeFootMove(left, speed, state.braking,
				std::ceil(speed / state.braking));
			const float limit = MeleeApproachRules::chargeStepSpeed(speed, 10, state.braking, slow, coast);
			speed = std::min({left, speed + state.braking, limit});
			steps.push_back(speed);
			left -= speed;
			coast |= slow;
		}
		ASSERT_GE(steps.size(), tail.size());
		for (size_t i = 0; i < tail.size(); ++i)
			EXPECT_NEAR(steps[steps.size() - tail.size() + i], tail[i], 0.005f);
	};
	check(15, {3.333f, 6.667f, 3.333f, 1.667f});
	check(215.058f, {6.667f, 6.667f, 3.333f, 3.333f, 3.333f, 1.725f});
	state.finalPathSegment = false;
	EXPECT_FALSE(RotwkLocomotorRules::usesHordeAnchorDiscreteBraking(state));
}

TEST(RotwkLocomotorRulesTest, AStandingFourWheelerOnTheGroundTurnsAboutItsCenterBeforeItStrikes)
{
	using RotwkLocomotorRules::ContactTurner;
	const ContactTurner smaugOnFoot{.fourWheels = true, .normalSet = true, .groundLayer = true, .canStand = true};
	EXPECT_TRUE(turnsAboutCenterToStrike(smaugOnFoot));
	EXPECT_FALSE(BuildingReachRules::skipsContactAimOnEnter(true, turnsAboutCenterToStrike(smaugOnFoot), true));
	const auto strikesAtOnce = [&](auto change) {
		auto turner = smaugOnFoot;
		change(turner);
		return BuildingReachRules::skipsContactAimOnEnter(true, turnsAboutCenterToStrike(turner), true);
	};
	EXPECT_TRUE(strikesAtOnce([](auto& bird) { bird.fourWheels = false; }));
	EXPECT_TRUE(strikesAtOnce([](auto& mountedHero) { mountedHero.normalSet = false; }));
	EXPECT_TRUE(strikesAtOnce([](auto& onWall) { onWall.groundLayer = false; }));
	EXPECT_TRUE(strikesAtOnce([](auto& flyer) { flyer.airborne = true; }));
	EXPECT_TRUE(strikesAtOnce([](auto& neverStands) { neverStands.canStand = false; }));
	EXPECT_TRUE(strikesAtOnce([](auto& passenger) { passenger.contained = true; }));
}

TEST(RotwkLocomotorRulesTest, AHordeAnchorCutsItsLastStepToTheDistanceLeft)
{
	struct Recording { float distance, speed, braking; };
	for (const Recording& recorded : {Recording{3.5f, 7.70f, 2.75f}, {2.67f, 7.0f, 2.5f}, {1.59f, 5.25f, 2.625f}})
	{
		SCOPED_TRACE(recorded.distance);
		const float delta = recorded.speed - recorded.distance;
		const float scale = RotwkLocomotorRules::steeringImpulseScale(delta, recorded.braking,
			{true, recorded.distance, recorded.speed, recorded.braking, recorded.speed});
		EXPECT_FLOAT_EQ(recorded.speed - delta * scale, recorded.distance);
	}
}

TEST(RotwkLocomotorRulesTest, AnAngledOrderOnTheLastStepStillBrakesByOneStep)
{
	constexpr float BRAKING = 2.75f;
	constexpr float DELTA = 8.0f;
	const auto change = [&](float speedAlongWay, bool plainFinalBrake, float distance) {
		return DELTA * RotwkLocomotorRules::steeringImpulseScale(DELTA, BRAKING,
			{plainFinalBrake, distance, 7.70f, BRAKING, speedAlongWay});
	};
	EXPECT_FLOAT_EQ(change(7.70f * 0.9f, true, 3.5f), BRAKING);
	EXPECT_FLOAT_EQ(change(0.0f, true, 3.5f), BRAKING);
	EXPECT_FLOAT_EQ(change(7.70f, false, 3.5f), BRAKING);
	EXPECT_FLOAT_EQ(change(7.70f, true, 4.95f), BRAKING);
}

TEST(RotwkLocomotorRulesTest, WheeledCreepDoesNotAddToTheFirstAcceleration)
{
	using namespace RotwkLocomotorRules;
	const float speed = steeringSpeed(0.1f, 0.0f, true);
	EXPECT_FLOAT_EQ(speed + 2.5f, 2.5f);
	EXPECT_FLOAT_EQ(speed + 5.25f, 5.25f);
	EXPECT_FLOAT_EQ(steeringSpeed(0.1f, 0.0f, false), 0.1f);
	EXPECT_FLOAT_EQ(steeringSpeed(2.5f, 2.5f, true), 2.5f);
}

static RotwkLocomotorRules::FreeWalk freeHeroWalk()
{
	RotwkLocomotorRules::FreeWalk walk;
	walk.defaultPhysics = true;
	walk.hero = true;
	walk.twoLegs = true;
	walk.plainMove = true;
	walk.onGround = true;
	return walk;
}

TEST(RotwkLocomotorRulesTest, OnlyAFreeHeroWithoutPhysicsKeepsHisSpeedAtRest)
{
	using namespace RotwkLocomotorRules;
	EXPECT_TRUE(keepsTravelSpeedAtRest(freeHeroWalk()));
	for (bool FreeWalk::* needed : {&FreeWalk::defaultPhysics, &FreeWalk::hero, &FreeWalk::twoLegs,
		&FreeWalk::plainMove, &FreeWalk::onGround})
	{
		FreeWalk walk = freeHeroWalk();
		walk.*needed = false;
		EXPECT_FALSE(keepsTravelSpeedAtRest(walk));
	}
	for (bool FreeWalk::* barred : {&FreeWalk::contained, &FreeWalk::hasTarget, &FreeWalk::charging})
	{
		FreeWalk walk = freeHeroWalk();
		walk.*barred = true;
		EXPECT_FALSE(keepsTravelSpeedAtRest(walk));
	}
}

TEST(RotwkLocomotorRulesTest, OnlyTheArrivalStepLeavesASpeedForTheNextStart)
{
	using namespace RotwkLocomotorRules;
	EXPECT_FLOAT_EQ(speedKeptOnArrival(5.0f, 5.0f, 1.0f, 5.0f), 5.0f);
	EXPECT_FLOAT_EQ(speedKeptOnArrival(5.9f, 5.0f, 1.0f, 5.0f), 5.0f);
	EXPECT_FLOAT_EQ(speedKeptOnArrival(40.0f, 10.0f, 1.0f, 10.0f), 0.0f);
}

TEST(RotwkLocomotorRulesTest, AFreeRestartTakesTheKeptSpeedOnlyFromRest)
{
	using namespace RotwkLocomotorRules;
	const float kept = freeRestartSpeed(true, 0.0f, 5.0f);
	EXPECT_FLOAT_EQ(kept, 5.0f);
	EXPECT_TRUE(usesFastTurnRadius(kept, kept, 10.0f));
	EXPECT_FALSE(usesFastTurnRadius(5.0f, 0.0f, 10.0f));
	EXPECT_FLOAT_EQ(freeRestartSpeed(false, 0.0f, 5.0f), 0.0f);
	EXPECT_FLOAT_EQ(freeRestartSpeed(true, 10.0f, 5.0f), 0.0f);
}

TEST(RotwkLocomotorRulesTest, FlightPathAdvancesPreviousSpeedBeforeAccelerating)
{
	using namespace RotwkLocomotorRules;
	const float first = advanceFlightDistance(0.0f, 300.0f, 0.0f, 21.6f);
	EXPECT_FLOAT_EQ(first, 0.0f);
	const float speed = nextFlightSpeed(0.0f, 24.0f, 12.0f, 4.8f, 0.0f, 21.6f, 0.0f);
	EXPECT_FLOAT_EQ(speed, 12.0f);
	EXPECT_FLOAT_EQ(advanceFlightDistance(first, 300.0f, speed, 21.6f), 12.0f);
	EXPECT_FLOAT_EQ(advanceFlightDistance(0.0f, 300.0f, 24.0f, 21.6f), 21.6f);
	EXPECT_FLOAT_EQ(advanceFlightDistance(295.0f, 300.0f, speed, 21.6f), 300.0f);
}

namespace
{
RotwkLocomotorRules::CavalryBend cruisingBend()
{
	RotwkLocomotorRules::CavalryBend bend;
	bend.cavalryAnchor = true;
	bend.normalSet = true;
	bend.plainDestination = true;
	bend.turn = 1.0472f;
	bend.turnRate = 1.2566f;
	bend.maxTurnWithoutReform = 1.7453f;
	bend.speed = 20.0f;
	bend.commandedSpeed = 20.0f;
	return bend;
}
}

TEST(RotwkLocomotorRulesTest, CruisingCavalryKeepsItsSpeedThroughABendFinishedInOneFrame)
{
	using namespace RotwkLocomotorRules;
	EXPECT_TRUE(keepsSpeedThroughBend(cruisingBend(), 20.0f));
	CavalryBend left = cruisingBend();
	left.turn = -left.turn;
	EXPECT_TRUE(keepsSpeedThroughBend(left, 20.0f));
}

TEST(RotwkLocomotorRulesTest, CavalryBendLeavesBrakingAndAcceleratingAlone)
{
	using namespace RotwkLocomotorRules;
	EXPECT_FALSE(keepsSpeedThroughBend(cruisingBend(), 17.5f));
	CavalryBend rising = cruisingBend();
	rising.speed = 10.0f;
	EXPECT_FALSE(keepsSpeedThroughBend(rising, 20.0f));
}

TEST(RotwkLocomotorRulesTest, CavalryBendNeedsATurnThatEndsThisFrame)
{
	using namespace RotwkLocomotorRules;
	CavalryBend limited = cruisingBend();
	limited.turn = 1.3f;
	EXPECT_FALSE(keepsSpeedThroughBend(limited, 20.0f));
	CavalryBend straight = cruisingBend();
	straight.turn = 0.0f;
	EXPECT_FALSE(keepsSpeedThroughBend(straight, 20.0f));
	CavalryBend narrow = cruisingBend();
	narrow.maxTurnWithoutReform = 0.7854f;
	EXPECT_FALSE(keepsSpeedThroughBend(narrow, 20.0f));
}

TEST(RotwkLocomotorRulesTest, CavalryBendIsForPlainMarchesOfPureHordesOnly)
{
	using namespace RotwkLocomotorRules;
	for (bool CavalryBend::* needed : {&CavalryBend::cavalryAnchor, &CavalryBend::normalSet, &CavalryBend::plainDestination})
	{
		CavalryBend bend = cruisingBend();
		bend.*needed = false;
		EXPECT_FALSE(keepsSpeedThroughBend(bend, 20.0f));
	}
	for (bool CavalryBend::* excluded : {&CavalryBend::charging, &CavalryBend::reforming, &CavalryBend::combined, &CavalryBend::holdsHeading})
	{
		CavalryBend bend = cruisingBend();
		bend.*excluded = true;
		EXPECT_FALSE(keepsSpeedThroughBend(bend, 20.0f));
	}
}

namespace
{
constexpr float TWELVE_DEGREES = 0.2094395f;

std::optional<RotwkLocomotorRules::PathPoint> cornerStep(RotwkLocomotorRules::PathPoint corner,
	std::vector<RotwkLocomotorRules::PathPoint> rest,
	const std::function<bool(RotwkLocomotorRules::PathPoint, RotwkLocomotorRules::PathPoint)>& passable)
{
	size_t used = 0;
	return RotwkLocomotorRules::stepThroughCorner({0.0f, 0.0f}, corner, 20.0f,
		[&]() -> std::optional<RotwkLocomotorRules::PathPoint> {
			if (used == rest.size())
				return std::nullopt;
			return rest[used++];
		}, [](auto from, auto to) { return std::hypot(to.x - from.x, to.y - from.y); }, passable);
}

bool alwaysPassable(RotwkLocomotorRules::PathPoint, RotwkLocomotorRules::PathPoint)
{
	return true;
}
}

TEST(RotwkLocomotorRulesTest, StepThroughCornerSpendsItsRestOnTheNextPiece)
{
	const float x = std::cos(TWELVE_DEGREES), y = -std::sin(TWELVE_DEGREES);
	const auto end = cornerStep({12.4f, 0.0f}, {{12.4f + 100.0f * x, 100.0f * y}}, alwaysPassable);
	ASSERT_TRUE(end);
	EXPECT_NEAR(end->x, 12.4f + 7.6f * x, 0.01f);
	EXPECT_NEAR(end->y, 7.6f * y, 0.01f);
	EXPECT_NEAR(std::atan2(end->y, end->x) * 57.29578f, -4.56f, 0.01f);
}

TEST(RotwkLocomotorRulesTest, StepThroughCornerPassesSeveralNodes)
{
	const auto end = cornerStep({10.0f, 0.0f}, {{10.0f, 4.0f}, {10.0f, 4.0f}, {100.0f, 4.0f}}, alwaysPassable);
	ASSERT_TRUE(end);
	EXPECT_NEAR(end->x, 16.0f, 0.001f);
	EXPECT_NEAR(end->y, 4.0f, 0.001f);
}

TEST(RotwkLocomotorRulesTest, StepThroughCornerAsksForEveryPieceNotForTheChord)
{
	const auto clearOfTheWall = [](RotwkLocomotorRules::PathPoint from, RotwkLocomotorRules::PathPoint to) {
		const float side = (12.4f - from.x) * (to.y - from.y) - (0.1f - from.y) * (to.x - from.x);
		return !(from.x < 12.0f && to.x > 12.8f && side > 0.0f);
	};
	EXPECT_FALSE(clearOfTheWall({0.0f, 0.0f}, {17.774f, 5.374f}));
	const auto end = cornerStep({12.4f, 0.0f}, {{112.4f, 100.0f}}, clearOfTheWall);
	ASSERT_TRUE(end);
	EXPECT_NEAR(end->x, 17.774f, 0.001f);
	EXPECT_NEAR(end->y, 5.374f, 0.001f);
}

TEST(RotwkLocomotorRulesTest, StepThroughCornerIsRefusedByABlockedPieceAndByThePathEnd)
{
	int pieces = 0;
	const auto secondBlocked = [&](RotwkLocomotorRules::PathPoint, RotwkLocomotorRules::PathPoint) { return ++pieces < 2; };
	EXPECT_FALSE(cornerStep({12.4f, 0.0f}, {{100.0f, 50.0f}}, secondBlocked));
	EXPECT_FALSE(cornerStep({12.4f, 0.0f}, {{12.4f, 5.0f}}, alwaysPassable));
	EXPECT_FALSE(cornerStep({20.0f, 0.0f}, {{100.0f, 50.0f}}, alwaysPassable));
}

TEST(RotwkLocomotorRulesTest, StepThroughCornerIsTakenThoughItsChordRunsStraightAhead)
{
	using namespace RotwkLocomotorRules;
	const auto end = cornerStep({8.0f, 6.0f}, {{16.0f, 0.0f}, {200.0f, 0.0f}}, alwaysPassable);
	ASSERT_TRUE(end);
	EXPECT_FLOAT_EQ(end->x, 16.0f);
	EXPECT_FLOAT_EQ(end->y, 0.0f);
	CavalryBend ahead = cruisingBend();
	ahead.turn = 0.0f;
	EXPECT_TRUE(carriesThroughBend(ahead, 20.0f, 16.0f));
	EXPECT_FALSE(carriesThroughBend(ahead, 20.0f, 20.0f));
	EXPECT_FALSE(carriesThroughBend(ahead, 17.5f, 16.0f));
	EXPECT_TRUE(carriesThroughBend(cruisingBend(), 20.0f, 18.0f));
}

TEST(RotwkLocomotorRulesTest, StepThroughCornerNeverPassesTheHeldFirstStep)
{
	using namespace RotwkLocomotorRules;
	CavalryBend held = cruisingBend();
	held.holdsHeading = holdFirstStepHeading(0.0f, 1000.0f, 1000.0f, 8.0f, 6.0f);
	EXPECT_TRUE(held.holdsHeading);
	EXPECT_FALSE(carriesThroughBend(held, 20.0f, 16.0f));
}

TEST(RotwkLocomotorRulesTest, ChecksumTellsACoastFromACarriedStep)
{
	using RotwkLocomotorRules::brakingMemory;
	EXPECT_EQ(brakingMemory(false, false), 0u);
	EXPECT_NE(brakingMemory(true, false), 0u);
	EXPECT_NE(brakingMemory(false, true), 0u);
	EXPECT_NE(brakingMemory(true, false), brakingMemory(false, true));
	EXPECT_NE(brakingMemory(true, true), brakingMemory(true, false));
	EXPECT_NE(brakingMemory(true, true), brakingMemory(false, true));
}

TEST(RotwkLocomotorRulesTest, TheCrewOfGrondScalesItsBraking)
{
	using namespace RotwkLocomotorRules;
	constexpr float BASE = 0.4f;
	EXPECT_FLOAT_EQ(1.2f, crewBraking(BASE, 3.0f));
	EXPECT_FLOAT_EQ(0.4f, crewBraking(BASE, 1.0f));
	EXPECT_FLOAT_EQ(4.8f, walkerStepLength(6.0f, 0.0f, 1.2f, crewBraking(BASE, 3.0f)));
	EXPECT_FLOAT_EQ(1.6f, walkerStepLength(2.0f, 0.0f, 0.4f, crewBraking(BASE, 1.0f)));
}

TEST(RotwkLocomotorRulesTest, GrondWithoutCrewKeepsABrakeItCanDivideBy)
{
	EXPECT_FLOAT_EQ(0.4f, RotwkLocomotorRules::crewBraking(0.4f, 0.0f));
}

TEST(RotwkLocomotorRulesTest, FrameAfterACornerBrakesFromTheFullSpeed)
{
	using namespace RotwkLocomotorRules;
	CavalryBend after = cruisingBend();
	after.leavesCorner = true;
	constexpr float CHORD = 17.32f;
	EXPECT_FLOAT_EQ(steeringSpeedAfterBend(after, CHORD), 20.0f);
	EXPECT_FLOAT_EQ(steeringSpeedAfterBend(cruisingBend(), CHORD), CHORD);
	after.plainDestination = false;
	EXPECT_FLOAT_EQ(steeringSpeedAfterBend(after, CHORD), CHORD);
	EXPECT_TRUE(shouldBrakeFootMove(55.0f, 20.0f, 7.5f, 3.0f));
	EXPECT_FALSE(shouldBrakeFootMove(55.0f, CHORD, 7.5f, 3.0f));
}
