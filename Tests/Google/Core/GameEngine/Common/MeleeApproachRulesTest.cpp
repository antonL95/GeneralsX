#include <gtest/gtest.h>

#include <cmath>

#include "GameLogic/MeleeApproachRules.h"

TEST(MeleeApproachRulesTest, StagedMonsterMustStartAtRestWithOneStepRates)
{
	using MeleeApproachRules::canOpenMonsterStage;
	EXPECT_TRUE(canOpenMonsterStage(1, 1, 0, 0, 3, 0.26f));
	EXPECT_TRUE(canOpenMonsterStage(1, 1, 0, 3, 0, 0.26f));
	EXPECT_FALSE(canOpenMonsterStage(0, 1, 0, 0, 3, 0.26f));
	EXPECT_FALSE(canOpenMonsterStage(1, 2, 0, 0, 3, 0.26f));
	EXPECT_FALSE(canOpenMonsterStage(1, 1, 1, 0, 3, 0.26f));
	EXPECT_FALSE(canOpenMonsterStage(1, 1, 0, 1, 2, 0.26f));
}

TEST(MeleeApproachRulesTest, FirstSwingNeedsAnAllowedArcAndOneTurnBeforeImpact)
{
	using MeleeApproachRules::canTurnDuringSwing;
	EXPECT_TRUE(canTurnDuringSwing(0.297f, 1.25f, true, 3));
	EXPECT_TRUE(canTurnDuringSwing(-1.25f, 1.25f, true, 3));
	EXPECT_FALSE(canTurnDuringSwing(0.249f, 1.25f, false, 3));
	EXPECT_FALSE(canTurnDuringSwing(-1.26f, 1.25f, true, 3));
	EXPECT_FALSE(canTurnDuringSwing(1.26f, 1.25f, true, 3));
	EXPECT_FALSE(canTurnDuringSwing(0, 0, true, 3));
	EXPECT_FALSE(canTurnDuringSwing(0, 1.25f, true, 1));
}

TEST(MeleeApproachRulesTest, ContactLineOnlyExcludesTheVictimDuringTheCheck)
{
	struct Agent
	{
		int ignored;
		int getIgnoredObstacleID() const { return ignored; }
		void ignoreObstacleID(int id) { ignored = id; }
	};
	for (int previous : {0, 53, 54})
	{
		for (int occupant : {53, 54})
		{
			Agent agent{previous};
			bool checked = false;
			const bool clear = MeleeApproachRules::clearContactLine(agent, 53, 0, [&] {
				checked = true;
				EXPECT_EQ(agent.ignored, 53);
				return agent.ignored == occupant;
			});
			EXPECT_EQ(checked, previous != 54);
			EXPECT_EQ(clear, previous != 54 && occupant == 53);
			EXPECT_EQ(agent.ignored, previous);
		}
	}
}

TEST(MeleeApproachRulesTest, ContactTravelRequiresForwardMotionAndADirectSegment)
{
	EXPECT_TRUE(MeleeApproachRules::followsContact(593.8591f, -0.0232f, true));
	EXPECT_TRUE(MeleeApproachRules::followsContact(1.0f, 0.0349f, true));
	EXPECT_FALSE(MeleeApproachRules::followsContact(1.0f, 0.035f, true));
	EXPECT_FALSE(MeleeApproachRules::followsContact(1.0f, -0.035f, true));
	EXPECT_FALSE(MeleeApproachRules::followsContact(0.0f, 0.0f, true));
	EXPECT_FALSE(MeleeApproachRules::followsContact(-1.0f, 0.0f, true));
	EXPECT_FALSE(MeleeApproachRules::followsContact(1.0f, 0.0f, false));
}

TEST(MeleeApproachRulesTest, SharedStepRequiresAnAxialHeadingOrReversal)
{
	EXPECT_TRUE(MeleeApproachRules::canStepAlongAxis(0.0f, 3.1416f, 0.0f));
	EXPECT_TRUE(MeleeApproachRules::canStepAlongAxis(-3.1416f, 0.0f, 0.0f));
	EXPECT_FALSE(MeleeApproachRules::canStepAlongAxis(1.5708f, 1.5708f, 0.0f));
	EXPECT_FALSE(MeleeApproachRules::canStepAlongAxis(0.035f, 3.1066f, 0.0f));
	EXPECT_TRUE(MeleeApproachRules::canStepAlongAxis(0.04f, 3.1016f, 0.05f));
}

TEST(MeleeApproachRulesTest, StagingAddsTheStructureBoundBeforeApplyingTolerance)
{
	const auto farm = MeleeApproachRules::staging(48.0f, 20.0f, 63.64935f);
	EXPECT_NEAR(farm.distance, 111.64935f, 0.0001f);
	EXPECT_FALSE(farm.required(130.0f * 130.0f));
	EXPECT_TRUE(farm.required(160.0f * 160.0f));
	EXPECT_FALSE(farm.required(110.5f * 110.5f + 0.25f));
	const auto well = MeleeApproachRules::staging(48.0f, 20.0f, 50.0f);
	EXPECT_TRUE(well.required(118.0f * 118.0f));
	EXPECT_FALSE(well.required(117.9f * 117.9f));
}

TEST(MeleeApproachRulesTest, CompletedStructureApproachCanHandOverBeyondTheUnitThreshold)
{
	const auto unit = MeleeApproachRules::staging(48.0f, 20.0f, 0.0f);
	const auto market = MeleeApproachRules::staging(48.0f, 20.0f, 71.06511f);
	const auto barrack = MeleeApproachRules::staging(48.0f, 20.0f, 98.99495f);
	EXPECT_TRUE(unit.required(70.5f * 70.5f));
	EXPECT_FALSE(market.required(110.5f * 110.5f + 0.25f));
	EXPECT_FALSE(barrack.required(140.5f * 140.5f + 0.25f));
	EXPECT_FALSE(MeleeApproachRules::staging(0.0f, 20.0f, 50.0f).required(40000.0f));
	EXPECT_EQ(MeleeApproachRules::staging(48.0f, -1.0f, 0.0f).threshold, 48.0f);
}

TEST(MeleeApproachRulesTest, KeepsMomentumOnlyTowardTheVictim)
{
	EXPECT_TRUE(MeleeApproachRules::facesApproach(1.0f));
	EXPECT_FALSE(MeleeApproachRules::facesApproach(0.0f));
	EXPECT_FALSE(MeleeApproachRules::facesApproach(-1.0f));
}

TEST(MeleeApproachRulesTest, ContactTurnUsesTheWeaponToleranceWithAnAngularFloor)
{
	EXPECT_FALSE(MeleeApproachRules::needsContactTurn(0.034f, 0.0f));
	EXPECT_TRUE(MeleeApproachRules::needsContactTurn(0.035f, 0.0f));
	EXPECT_TRUE(MeleeApproachRules::needsContactTurn(-0.035f, 0.0f));
	EXPECT_FALSE(MeleeApproachRules::needsContactTurn(-0.5f, 1.0f));
	EXPECT_TRUE(MeleeApproachRules::needsContactTurn(1.0f, 1.0f));
}

TEST(MeleeApproachRulesTest, DirectApproachRequiresBothFacingAndTravelWithinContactTolerance)
{
	EXPECT_TRUE(MeleeApproachRules::isDirectApproach(0.0f, 0.0f, 0.0f));
	EXPECT_FALSE(MeleeApproachRules::isDirectApproach(0.011f, -0.289f, 0.0f));
	EXPECT_FALSE(MeleeApproachRules::isDirectApproach(-0.035f, 0.0f, 0.0f));
	EXPECT_TRUE(MeleeApproachRules::isDirectApproach(0.04f, -0.04f, 0.05f));
}

TEST(MeleeApproachRulesTest, HandsOverOnlyStrictlyInsideTheThreshold)
{
	EXPECT_TRUE(MeleeApproachRules::shouldHandOver(58.0f * 58.0f, 68.0f));
	EXPECT_FALSE(MeleeApproachRules::shouldHandOver(68.0f * 68.0f, 68.0f));
	EXPECT_FALSE(MeleeApproachRules::shouldHandOver(75.0f * 75.0f, 68.0f));
}

TEST(MeleeApproachRulesTest, NoThresholdNeverHandsOver)
{
	EXPECT_FALSE(MeleeApproachRules::shouldHandOver(0.0f, 0.0f));
	EXPECT_FALSE(MeleeApproachRules::shouldHandOver(1.0f, -5.0f));
}

TEST(MeleeApproachRulesTest, FootChargeIncludesOneRadiusInTheStagingThreshold)
{
	const auto stage = MeleeApproachRules::staging(48.0f, 20.0f, 8.0f);
	EXPECT_FLOAT_EQ(25.0f, MeleeApproachRules::chargeContactDistance(22.5f, 10.0f));
	EXPECT_FALSE(stage.required(75.0f * 75.0f));
	EXPECT_TRUE(stage.required(76.0f * 76.0f));
}

TEST(MeleeApproachRulesTest, FootChargeCoastsAfterBrakingUntilTheNextLeg)
{
	const float rate = 13.0f / 3.0f;
	using MeleeApproachRules::chargeStepSpeed;
	EXPECT_FLOAT_EQ(2 * rate, chargeStepSpeed(13, 13, rate, true, false));
	EXPECT_FLOAT_EQ(rate, chargeStepSpeed(2 * rate, 13, rate, true, true));
	EXPECT_FLOAT_EQ(rate, chargeStepSpeed(rate, 13, rate, false, true));
	EXPECT_FLOAT_EQ(rate, chargeStepSpeed(rate, 13, rate, true, true));
	EXPECT_FLOAT_EQ(13, chargeStepSpeed(rate, 13, rate, false, false));
	EXPECT_FLOAT_EQ(2, chargeStepSpeed(rate, 2, rate, true, true));
}

TEST(MeleeApproachRulesTest, TheIntermediatePointAgainstAUnitIsMeasuredFromItsEdge)
{
	const auto stage = MeleeApproachRules::staging(48.0f, 20.0f, 8.0f);
	EXPECT_EQ(stage.distance, 56.0f);
	EXPECT_FALSE(stage.required(75.0f * 75.0f));
	EXPECT_TRUE(stage.required(115.0f * 115.0f));
	const auto point = [](float value) {
		return MeleeApproachRules::snapToCell(value, 10.0f, [](float v) { return std::floor(v); });
	};
	EXPECT_EQ(point(2050.0f + stage.distance), 2100.5f);
	EXPECT_EQ(point(2050.0f - stage.distance), 1990.5f);
	EXPECT_EQ(point(2089.6f), 2080.5f);
	EXPECT_EQ(point(2010.4f), 2010.5f);
}

TEST(MeleeApproachRulesTest, AFastEnoughCrusherWalksOnThroughMeleeRangeUntilTheFirstContact)
{
	using MeleeApproachRules::continuesCrushApproach;
	using MeleeApproachRules::CrushApproach;
	const CrushApproach fast{true, false, true, false, true, false, true};
	EXPECT_TRUE(continuesCrushApproach(fast));
	CrushApproach slow = fast;
	slow.reachesCrushSpeed = false;
	EXPECT_FALSE(continuesCrushApproach(slow));
	CrushApproach disabled = fast;
	disabled.useCrushAttack = false;
	EXPECT_FALSE(continuesCrushApproach(disabled));
	CrushApproach crushed = fast;
	crushed.hasCrushContact = true;
	EXPECT_FALSE(continuesCrushApproach(crushed));
	CrushApproach horde = fast;
	horde.hordeOrMember = true;
	EXPECT_FALSE(continuesCrushApproach(horde));
	CrushApproach structure = fast;
	structure.victimIsStructure = true;
	EXPECT_FALSE(continuesCrushApproach(structure));
	CrushApproach ranged = fast;
	ranged.meleeWeapon = false;
	EXPECT_FALSE(continuesCrushApproach(ranged));
	CrushApproach light = fast;
	light.canCrush = false;
	EXPECT_FALSE(continuesCrushApproach(light));
}
