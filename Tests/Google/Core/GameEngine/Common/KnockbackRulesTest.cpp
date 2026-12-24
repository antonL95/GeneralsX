#include <cmath>
#include <gtest/gtest.h>

#include "GameLogic/KnockbackRules.h"

namespace
{
float testAtan2(float y, float x) { return std::atan2(y, x); }
float testCos(float a) { return std::cos(a); }
float testSin(float a) { return std::sin(a); }
float testSqrt(float v) { return std::sqrt(v); }
float testCeil(float v) { return std::ceil(v); }

constexpr KnockbackRules::MathOps kTestMath{
	&testAtan2, &testCos, &testSin, &testSqrt, &testCeil,
};
}

TEST(KnockbackRulesTest, CrushKnockbackResolvesFromContainingHorde)
{
	const auto hordeSpec = KnockbackRules::resolveCrushKnockback(true, 40.0f, 1.0f, 0.0f, 0.0f);
	EXPECT_FLOAT_EQ(hordeSpec.amount, 40.0f);
	EXPECT_FLOAT_EQ(hordeSpec.zFactor, 1.0f);

	const auto soloSpec = KnockbackRules::resolveCrushKnockback(false, 40.0f, 1.0f, 30.0f, 0.5f);
	EXPECT_FLOAT_EQ(soloSpec.amount, 30.0f);
	EXPECT_FLOAT_EQ(soloSpec.zFactor, 0.5f);
}

TEST(KnockbackRulesTest, CrushKnockbackTakesPriorityOverRamPowerAndSkipsStunned)
{
	EXPECT_EQ(KnockbackRules::selectCrushLaunch(40.0f, 30.0f, false), KnockbackRules::CrushLaunchKind::CrushKnockback);
	EXPECT_EQ(KnockbackRules::selectCrushLaunch(0.0f, 30.0f, false), KnockbackRules::CrushLaunchKind::RamPower);
	EXPECT_EQ(KnockbackRules::selectCrushLaunch(0.0f, 0.0f, false), KnockbackRules::CrushLaunchKind::None);
	EXPECT_EQ(KnockbackRules::selectCrushLaunch(40.0f, 30.0f, true), KnockbackRules::CrushLaunchKind::None);
	EXPECT_EQ(KnockbackRules::selectCrushLaunch(0.0f, 30.0f, true), KnockbackRules::CrushLaunchKind::None);
}

TEST(KnockbackRulesTest, CrushVelocityUsesLinearRateAndClampsAngleToForwardHemisphere)
{
	const auto forward = KnockbackRules::crushKnockbackVelocity(0.0f, 10.0f, 0.0f, 40.0f, 1.0f, 5.0f, kTestMath);
	EXPECT_NEAR(forward.x, 8.0f, 1e-5f);
	EXPECT_NEAR(forward.y, 0.0f, 1e-5f);
	EXPECT_NEAR(forward.z, 8.0f, 1e-5f);

	const auto behind = KnockbackRules::crushKnockbackVelocity(0.0f, -10.0f, 1.0f, 40.0f, 1.0f, 5.0f, kTestMath);
	EXPECT_NEAR(behind.x, 0.0f, 1e-4f);
	EXPECT_NEAR(behind.y, 8.0f, 1e-4f);
	EXPECT_NEAR(behind.z, 8.0f, 1e-5f);
}

TEST(KnockbackRulesTest, MetaImpactAllowsVictimsKilledThisFrameAndSkipsOlderCorpses)
{
	EXPECT_TRUE(KnockbackRules::metaImpactAllowsVictimLifeState(false, false, false, 0u, 30u));
	EXPECT_FALSE(KnockbackRules::metaImpactAllowsVictimLifeState(false, true, false, 0u, 30u));

	EXPECT_TRUE(KnockbackRules::metaImpactAllowsVictimLifeState(true, false, true, 30u, 30u));
	EXPECT_TRUE(KnockbackRules::metaImpactAllowsVictimLifeState(true, true, true, 30u, 30u));

	EXPECT_FALSE(KnockbackRules::metaImpactAllowsVictimLifeState(true, false, true, 29u, 30u));
	EXPECT_FALSE(KnockbackRules::metaImpactAllowsVictimLifeState(true, true, true, 29u, 30u));
	EXPECT_FALSE(KnockbackRules::metaImpactAllowsVictimLifeState(true, false, false, 30u, 30u));
}

TEST(KnockbackRulesTest, WeaponImpactGuardsStunnedAndImmuneVictims)
{
	EXPECT_TRUE(KnockbackRules::weaponImpactAllowsLaunch(70.0f, false, false, false, false, 0.0f));
	EXPECT_FALSE(KnockbackRules::weaponImpactAllowsLaunch(70.0f, true, false, false, false, 0.0f));
	EXPECT_FALSE(KnockbackRules::weaponImpactAllowsLaunch(70.0f, false, true, false, false, 0.0f));
	EXPECT_FALSE(KnockbackRules::weaponImpactAllowsLaunch(70.0f, false, false, true, false, 0.0f));
	EXPECT_FALSE(KnockbackRules::weaponImpactAllowsLaunch(70.0f, false, false, false, true, 0.0f));
	EXPECT_FALSE(KnockbackRules::weaponImpactAllowsLaunch(70.0f, false, false, false, false, 1.0f));
	EXPECT_FALSE(KnockbackRules::weaponImpactAllowsLaunch(0.0f, false, false, false, false, 0.0f));
}

TEST(KnockbackRulesTest, ImpactLandingDistinguishesDeadSplattedFromAliveStunned)
{
	EXPECT_EQ(KnockbackRules::impactLandingOutcome(true), KnockbackRules::ImpactLandingOutcome::DeadSplatted);
	EXPECT_EQ(KnockbackRules::impactLandingOutcome(false), KnockbackRules::ImpactLandingOutcome::AliveStunned);
}

TEST(KnockbackRulesTest, ImpactFlightFramesFollowLaunchCurveArcLengthWithMinimumThree)
{
	const unsigned int knightsFrames = KnockbackRules::impactFlightFramesFromCurve(
		40.0f, 0.0f, 0.0f, 10.0f, 1.3f, 1.3f, 0.0f, 2.56f, 5u, kTestMath);
	EXPECT_EQ(knightsFrames, 4u);
	EXPECT_EQ(KnockbackRules::impactAirFramesAboveGround(knightsFrames), 3u);

	const unsigned int blastFrames = KnockbackRules::impactFlightFramesFromCurve(
		92.0f, 0.0f, 0.0f, 23.0f, 1.3f, 1.3f, 0.0f, 2.56f, 8u, kTestMath);
	EXPECT_LT(blastFrames, 8u);
	EXPECT_GE(blastFrames, 3u);

	const unsigned int shortFrames = KnockbackRules::impactFlightFramesFromCurve(
		4.0f, 0.0f, 0.0f, 1.0f, 1.3f, 1.3f, 0.0f, 2.56f, 1u, kTestMath);
	EXPECT_EQ(shortFrames, 3u);
	EXPECT_EQ(KnockbackRules::impactAirFramesAboveGround(0u), 0u);
}

TEST(KnockbackRulesTest, AnUnbracedStunnedVictimIsNotCrushedAgain)
{
	EXPECT_TRUE(KnockbackRules::passesStunnedVictim(false, true));
	EXPECT_FALSE(KnockbackRules::passesStunnedVictim(false, false));
	EXPECT_FALSE(KnockbackRules::passesStunnedVictim(true, true));
	EXPECT_FALSE(KnockbackRules::passesStunnedVictim(true, false));
}

TEST(KnockbackRulesTest, SingleRiderEndsAttackOnlyAfterTrampleThrowOfLivingTarget)
{
	EXPECT_TRUE(KnockbackRules::endsAttackAfterTrampleThrow(false, true, false, true, true, true));
	EXPECT_FALSE(KnockbackRules::endsAttackAfterTrampleThrow(true, true, false, true, true, true));
	EXPECT_FALSE(KnockbackRules::endsAttackAfterTrampleThrow(false, false, false, true, true, true));
	EXPECT_FALSE(KnockbackRules::endsAttackAfterTrampleThrow(false, true, true, true, true, true));
	EXPECT_FALSE(KnockbackRules::endsAttackAfterTrampleThrow(false, true, false, false, true, true));
	EXPECT_FALSE(KnockbackRules::endsAttackAfterTrampleThrow(false, true, false, true, false, true));
}

using KnockbackRules::TargetSearch;

TEST(KnockbackRulesTest, APickedNewVictimIsNeverInImpactFlight)
{
	EXPECT_TRUE(KnockbackRules::skipsNewVictimInFlight(TargetSearch::Acquire, true, true, true, false, false));
	EXPECT_FALSE(KnockbackRules::skipsNewVictimInFlight(TargetSearch::Acquire, false, true, true, false, false));
	EXPECT_FALSE(KnockbackRules::skipsNewVictimInFlight(TargetSearch::Acquire, true, false, true, false, false));
	EXPECT_FALSE(KnockbackRules::skipsNewVictimInFlight(TargetSearch::Acquire, true, true, false, false, false));
	EXPECT_FALSE(KnockbackRules::skipsNewVictimInFlight(TargetSearch::Acquire, true, true, true, true, false));
}

TEST(KnockbackRulesTest, NestedAttackKeepsGuardOrAttackMoveAfterThrow)
{
	EXPECT_FALSE(KnockbackRules::endsAttackAfterTrampleThrow(false, true, false, true, true, false));
}

TEST(KnockbackRulesTest, OnlyIndependentAttackersRetryWhenEveryCandidateFlies)
{
	EXPECT_TRUE(KnockbackRules::retryFlyingTargets(TargetSearch::Order, false, false, true));
	EXPECT_FALSE(KnockbackRules::retryFlyingTargets(TargetSearch::Order, true, false, true));
	EXPECT_FALSE(KnockbackRules::retryFlyingTargets(TargetSearch::Order, false, true, true));
	EXPECT_FALSE(KnockbackRules::retryFlyingTargets(TargetSearch::Order, false, false, false));
}

TEST(KnockbackRulesTest, WeaponCheckAcceptsTheOnlyFlyingCandidateForAnAIOrder)
{
	for (bool fromAI : {false, true})
	{
		EXPECT_TRUE(KnockbackRules::skipsNewVictimInFlight(TargetSearch::HordeFirstPass, fromAI, true, true, false, false));
		ASSERT_TRUE(KnockbackRules::retryFlyingTargets(TargetSearch::Order, false, false, true));
		EXPECT_FALSE(KnockbackRules::skipsNewVictimInFlight(TargetSearch::HordeFallback, fromAI, true, true, false, false));
		EXPECT_TRUE(KnockbackRules::skipsNewVictimInFlight(TargetSearch::HordeFallback, fromAI, true, true, false, true));
	}
	EXPECT_TRUE(KnockbackRules::skipsNewVictimInFlight(TargetSearch::HordeFirstPass, true, true, true, true, false));
	EXPECT_FALSE(KnockbackRules::skipsNewVictimInFlight(TargetSearch::HordeFirstPass, false, true, true, true, false));
	EXPECT_FALSE(KnockbackRules::retryFlyingTargets(TargetSearch::Acquire, false, false, true));
	EXPECT_TRUE(KnockbackRules::skipsNewVictimInFlight(TargetSearch::Acquire, true, true, true, false, false));
	EXPECT_TRUE(KnockbackRules::skipsNewVictimInFlight(TargetSearch::Order, true, true, true, false, false));
}
