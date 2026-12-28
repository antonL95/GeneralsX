#include <gtest/gtest.h>

#include <cmath>

#include "GameLogic/MeleeApproachRules.h"

TEST(MeleeApproachRulesTest, BowRiderInRangeOfAStandingVictimShootsInsteadOfRidingItDown)
{
	using MeleeApproachRules::RangedRider;
	const RangedRider bow{true, true, true, true, true, true};
	EXPECT_TRUE(MeleeApproachRules::shootsInsteadOfRiding(bow));
	for (bool RangedRider::* needed : {&RangedRider::cavalry, &RangedRider::standingShotSlot,
		&RangedRider::rangedWeapon, &RangedRider::turretWeapon,
		&RangedRider::victimInRange, &RangedRider::victimStands})
	{
		RangedRider other = bow;
		other.*needed = false;
		EXPECT_FALSE(MeleeApproachRules::shootsInsteadOfRiding(other));
	}
}

TEST(MeleeApproachRulesTest, BowRiderShootsStandingWithItsFirstAndItsSecondWeapon)
{
	EXPECT_TRUE(MeleeApproachRules::isStandingShotSlot(0));
	EXPECT_TRUE(MeleeApproachRules::isStandingShotSlot(1));
	EXPECT_FALSE(MeleeApproachRules::isStandingShotSlot(2));
}

namespace
{
constexpr MeleeApproachRules::WideWalker kFireDrake{true, false, MeleeApproachRules::Gait::ForwardWheels, 3, true, false};
}

TEST(MeleeApproachRulesTest, FireDrakeWalksToItsContactCell)
{
	EXPECT_TRUE(MeleeApproachRules::walksWideToContact(kFireDrake));
}

TEST(MeleeApproachRulesTest, OtherMonstersKeepTheirApproach)
{
	using MeleeApproachRules::Gait;
	using MeleeApproachRules::WideWalker;
	const WideWalker attackTroll{true, false, Gait::Other, 1, true, false};
	const WideWalker karadd{true, true, Gait::Other, 1, true, false};
	const WideWalker smaugOnFoot{true, false, Gait::ForwardWheels, 15, true, false};
	const WideWalker balrog{true, false, Gait::Other, 3, true, false};
	const WideWalker battleWagon{false, false, Gait::ForwardWheels, 3, true, false};
	for (const WideWalker& other : {attackTroll, karadd, smaugOnFoot, balrog, battleWagon})
		EXPECT_FALSE(MeleeApproachRules::walksWideToContact(other));
	WideWalker crushing = kFireDrake;
	crushing.ridesVictimDown = true;
	EXPECT_FALSE(MeleeApproachRules::walksWideToContact(crushing));
	WideWalker againstTroll = kFireDrake;
	againstTroll.singleCellVictim = false;
	EXPECT_FALSE(MeleeApproachRules::walksWideToContact(againstTroll));
}

TEST(MeleeApproachRulesTest, FireDrakeFinishesTheWalkOnlyToAStandingVictimItCanCrush)
{
	EXPECT_TRUE(MeleeApproachRules::finishesWideWalk(true, true, true));
	EXPECT_FALSE(MeleeApproachRules::finishesWideWalk(false, true, true));
	EXPECT_FALSE(MeleeApproachRules::finishesWideWalk(true, false, true));
	EXPECT_FALSE(MeleeApproachRules::finishesWideWalk(true, true, false));
}

TEST(MeleeApproachRulesTest, FireDrakeAlreadyInRangeStrikesFromWhereItStands)
{
	EXPECT_EQ(7u, MeleeApproachRules::contactWalkVictim(true, false, 7u, 0u));
	EXPECT_EQ(0u, MeleeApproachRules::contactWalkVictim(true, true, 7u, 0u));
	EXPECT_EQ(0u, MeleeApproachRules::contactWalkVictim(false, false, 7u, 0u));
}

TEST(MeleeApproachRulesTest, FireDrakeWalksToTheContactCellOfItsNextVictimToo)
{
	using MeleeApproachRules::nextContactWalkVictim;
	const auto outOfRange = [](unsigned victim) { return MeleeApproachRules::contactWalkVictim(true, false, victim, 0u); };
	const auto inRange = [](unsigned victim) { return MeleeApproachRules::contactWalkVictim(true, true, victim, 0u); };
	EXPECT_EQ(8u, nextContactWalkVictim(7u, 7u, 8u, 0u, outOfRange));
	EXPECT_EQ(8u, nextContactWalkVictim(7u, 0u, 8u, 0u, outOfRange));
	EXPECT_EQ(0u, nextContactWalkVictim(7u, 7u, 8u, 0u, inRange));
	EXPECT_EQ(7u, nextContactWalkVictim(7u, 7u, 7u, 0u, inRange));
	EXPECT_EQ(0u, nextContactWalkVictim(7u, 7u, 0u, 0u, outOfRange));
	EXPECT_EQ(8u, nextContactWalkVictim(7u, 8u, 8u, 0u, outOfRange));
	EXPECT_EQ(0u, nextContactWalkVictim(7u, 8u, 8u, 0u, inRange));
}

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

TEST(MeleeApproachRulesTest, AnAttackerExactlyAtHisAimToleranceTurnsInsteadOfWaiting)
{
	constexpr float HALF_TURN = 3.14159265f;
	for (const float tolerance : {0.035f, 0.5f * HALF_TURN, HALF_TURN})
	{
		for (const float angle : {tolerance, -tolerance})
		{
			const auto atLimit = MeleeApproachRules::checkAim(angle, tolerance);
			EXPECT_TRUE(atLimit.turns) << angle;
			EXPECT_FALSE(atLimit.aimed) << angle;
			EXPECT_EQ(atLimit.turns, MeleeApproachRules::needsContactTurn(angle, tolerance)) << angle;
			const auto inside = MeleeApproachRules::checkAim(0.99f * angle, tolerance);
			EXPECT_FALSE(inside.turns) << angle;
			EXPECT_TRUE(inside.aimed) << angle;
			const auto outside = MeleeApproachRules::checkAim(1.01f * angle, tolerance);
			EXPECT_TRUE(outside.turns) << angle;
			EXPECT_FALSE(outside.aimed) << angle;
		}
	}
}

TEST(MeleeApproachRulesTest, AFiringAnchorShootsBeforeItHasTurnedAndTurnsOnlyWhileItWindsUp)
{
	const float tolerance = 0.349f;
	for (const float angle : {3.1415f, -3.1415f, 1.5708f})
	{
		const auto ready = MeleeApproachRules::checkFiringAnchorAim(angle, tolerance, true);
		EXPECT_TRUE(ready.aimed) << angle;
		EXPECT_TRUE(ready.turns) << angle;
		const auto cooling = MeleeApproachRules::checkFiringAnchorAim(angle, tolerance, false);
		EXPECT_TRUE(cooling.aimed) << angle;
		EXPECT_FALSE(cooling.turns) << angle;
	}
	const auto ahead = MeleeApproachRules::checkFiringAnchorAim(0.0f, tolerance, true);
	EXPECT_TRUE(ahead.aimed);
	EXPECT_FALSE(ahead.turns);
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

TEST(MeleeApproachRulesTest, ARiderGoesStraightAtAVictimItCanRideDownAlsoFromAStand)
{
	using MeleeApproachRules::ridesVictimDown;
	using MeleeApproachRules::CrushApproach;
	const CrushApproach standing{true, false, true, false, true, false, false};
	EXPECT_TRUE(ridesVictimDown(standing));
	EXPECT_FALSE(MeleeApproachRules::continuesCrushApproach(standing));
	CrushApproach onFoot = standing;
	onFoot.canCrush = false;
	EXPECT_FALSE(ridesVictimDown(onFoot));
	CrushApproach troll = standing;
	troll.useCrushAttack = false;
	EXPECT_FALSE(ridesVictimDown(troll));
	CrushApproach member = standing;
	member.hordeOrMember = true;
	EXPECT_FALSE(ridesVictimDown(member));
	CrushApproach building = standing;
	building.victimIsStructure = true;
	EXPECT_FALSE(ridesVictimDown(building));
	CrushApproach archer = standing;
	archer.meleeWeapon = false;
	EXPECT_FALSE(ridesVictimDown(archer));
}

TEST(MeleeApproachRulesTest, EnteringCrushApproachHoldsSpeedForOneStepOnly)
{
	using MeleeApproachRules::advanceCrushApproachHold;

	int held = 0;
	EXPECT_FALSE(advanceCrushApproachHold(false, 42, 0, held));
	EXPECT_EQ(held, 0);
	EXPECT_TRUE(advanceCrushApproachHold(true, 42, 0, held));
	EXPECT_EQ(held, 42);
	EXPECT_FALSE(advanceCrushApproachHold(true, 42, 0, held));
	EXPECT_FALSE(advanceCrushApproachHold(false, 42, 0, held));
	EXPECT_EQ(held, 42);
	EXPECT_FALSE(advanceCrushApproachHold(true, 42, 0, held));
	EXPECT_TRUE(advanceCrushApproachHold(true, 99, 0, held));
	EXPECT_EQ(held, 99);
	EXPECT_FALSE(advanceCrushApproachHold(false, 0, 0, held));
	EXPECT_EQ(held, 0);

	auto simulate = [](float maxSpeed, float thresholdFraction, float accel, int ticks) {
		std::vector<float> steps;
		float speed = 0.0f;
		int heldVictim = 0;
		for (int i = 0; i < ticks; ++i)
		{
			const bool active = speed >= thresholdFraction * maxSpeed;
			const bool hold = advanceCrushApproachHold(active, 42, 0, heldVictim);
			const float desired = hold ? speed : maxSpeed;
			speed = speed + std::min(desired - speed, accel);
			steps.push_back(speed);
		}
		return steps;
	};

	const auto gothmog = simulate(18.0f, 0.50f, 2.25f, 8);
	ASSERT_EQ(gothmog.size(), 8u);
	EXPECT_FLOAT_EQ(gothmog[0], 2.25f);
	EXPECT_FLOAT_EQ(gothmog[3], 9.0f);
	EXPECT_FLOAT_EQ(gothmog[4], 9.0f);
	EXPECT_FLOAT_EQ(gothmog[5], 11.25f);
	EXPECT_FLOAT_EQ(gothmog[6], 13.5f);
	EXPECT_FLOAT_EQ(gothmog[7], 15.75f);

	const auto sharku = simulate(20.0f, 0.60f, 2.5f, 7);
	EXPECT_FLOAT_EQ(sharku[4], 12.5f);
	EXPECT_FLOAT_EQ(sharku[5], 12.5f);
	EXPECT_FLOAT_EQ(sharku[6], 15.0f);

	const auto khamul = simulate(21.0f, 0.56f, 5.25f, 5);
	EXPECT_FLOAT_EQ(khamul[2], 15.75f);
	EXPECT_FLOAT_EQ(khamul[3], 15.75f);
	EXPECT_FLOAT_EQ(khamul[4], 21.0f);
}

namespace
{
using MeleeApproachRules::ContactWalk;
using MeleeApproachRules::ContactWalker;
using MeleeApproachRules::Gait;

ContactWalker footHero(bool singleCell, Gait gait = Gait::TwoLegs)
{
	ContactWalker walker;
	walker.onFoot = true;
	walker.gait = gait;
	walker.singleCell = singleCell;
	return walker;
}
}

TEST(MeleeApproachRulesTest, SingleCellWalkersKeepTheirContactCell)
{
	ContactWalker infantry = footHero(true, Gait::Other);
	infantry.infantry = true;
	EXPECT_EQ(ContactWalk::IfTargetFits, MeleeApproachRules::contactWalk(infantry, false));
	infantry.crushes = true;
	EXPECT_EQ(ContactWalk::IfTargetFits, MeleeApproachRules::contactWalk(infantry, false));
	EXPECT_EQ(ContactWalk::No, MeleeApproachRules::contactWalk(footHero(true, Gait::Other), false));
	ContactWalker mounted = footHero(false, Gait::Other);
	mounted.onFoot = false;
	mounted.mountedHero = true;
	mounted.withinCap = false;
	EXPECT_EQ(ContactWalk::Always, MeleeApproachRules::contactWalk(mounted, true));
}

TEST(MeleeApproachRulesTest, AHeroOnForwardWheelsIsMountedWithoutTheCavalryKind)
{
	using MeleeApproachRules::isMountedHero;
	EXPECT_TRUE(isMountedHero({true, true, false, false, Gait::ForwardWheels}));
	EXPECT_TRUE(isMountedHero({true, true, false, false, Gait::Other}));
	EXPECT_TRUE(isMountedHero({true, false, false, false, Gait::ForwardWheels}));
	EXPECT_FALSE(isMountedHero({true, false, false, false, Gait::TwoLegs}));
	EXPECT_FALSE(isMountedHero({true, false, false, false, Gait::Other}));
	EXPECT_FALSE(isMountedHero({true, false, true, false, Gait::ForwardWheels}));
	EXPECT_FALSE(isMountedHero({true, false, false, true, Gait::ForwardWheels}));
	EXPECT_FALSE(isMountedHero({false, false, false, false, Gait::ForwardWheels}));
	EXPECT_FALSE(isMountedHero({false, true, false, false, Gait::ForwardWheels}));
}

TEST(MeleeApproachRulesTest, AMountedHeroBrakesOnlyBeforeAVictimItCannotCrush)
{
	ContactWalker rider;
	rider.mountedHero = true;
	rider.gait = Gait::ForwardWheels;
	EXPECT_EQ(ContactWalk::IfTargetFits, MeleeApproachRules::contactWalk(rider, false));
	EXPECT_EQ(ContactWalk::Always, MeleeApproachRules::contactWalk(rider, true));
	rider.crushes = true;
	EXPECT_EQ(ContactWalk::No, MeleeApproachRules::contactWalk(rider, false));
}

TEST(MeleeApproachRulesTest, LargerUnitsWalkToContactOnlyWhenTheyCannotCrush)
{
	for (Gait gait : {Gait::TwoLegs, Gait::ForwardWheels})
	{
		ContactWalker large = footHero(false, gait);
		large.infantry = true;
		EXPECT_EQ(ContactWalk::IfTargetFits, MeleeApproachRules::contactWalk(large, false));
		large.crushes = true;
		EXPECT_EQ(ContactWalk::No, MeleeApproachRules::contactWalk(large, false));
		large.crushes = false;
		large.withinCap = false;
		EXPECT_EQ(ContactWalk::No, MeleeApproachRules::contactWalk(large, false));
		large.withinCap = true;
		large.siegeEngine = true;
		EXPECT_EQ(ContactWalk::No, MeleeApproachRules::contactWalk(large, false));
	}
	ContactWalker huge = footHero(false, Gait::Other);
	huge.infantry = true;
	EXPECT_EQ(ContactWalk::No, MeleeApproachRules::contactWalk(huge, false));
}

TEST(MeleeApproachRulesTest, MonstersWalkToContactOnForwardWheelsWithoutCrushing)
{
	ContactWalker monster = footHero(false, Gait::ForwardWheels);
	monster.monster = true;
	EXPECT_EQ(ContactWalk::IfTargetFits, MeleeApproachRules::contactWalk(monster, false));
	monster.onFoot = false;
	monster.singleCell = true;
	EXPECT_EQ(ContactWalk::IfTargetFits, MeleeApproachRules::contactWalk(monster, false));
	monster.crushes = true;
	EXPECT_EQ(ContactWalk::No, MeleeApproachRules::contactWalk(monster, false));
	monster.crushes = false;
	monster.gait = Gait::TwoLegs;
	EXPECT_EQ(ContactWalk::No, MeleeApproachRules::contactWalk(monster, false));
}

TEST(MeleeApproachRulesTest, RamsWalkToContactOnlyAtStructures)
{
	ContactWalker ram;
	ram.siegeEngine = true;
	ram.gait = Gait::ForwardWheels;
	EXPECT_EQ(ContactWalk::Always, MeleeApproachRules::contactWalk(ram, true));
	EXPECT_EQ(ContactWalk::No, MeleeApproachRules::contactWalk(ram, false));
	ram.gait = Gait::Other;
	EXPECT_EQ(ContactWalk::No, MeleeApproachRules::contactWalk(ram, true));
	ram.gait = Gait::ForwardWheels;
	ram.monster = true;
	ram.singleCell = false;
	EXPECT_EQ(ContactWalk::No, MeleeApproachRules::contactWalk(ram, true));
}

TEST(MeleeApproachRulesTest, OrderedHugeWalkersFinishTheWalkToAStandingVictim)
{
	MeleeApproachRules::HugeWalk walking{};
	walking.hugeWalker = walking.monster = walking.ordered = walking.standingSingleVictim = walking.walking = true;
	EXPECT_TRUE(MeleeApproachRules::finishesWalkToContact(walking));
	for (auto change : {&MeleeApproachRules::HugeWalk::hugeWalker, &MeleeApproachRules::HugeWalk::monster,
		&MeleeApproachRules::HugeWalk::ordered, &MeleeApproachRules::HugeWalk::standingSingleVictim,
		&MeleeApproachRules::HugeWalk::walking})
	{
		MeleeApproachRules::HugeWalk other = walking;
		other.*change = false;
		EXPECT_FALSE(MeleeApproachRules::finishesWalkToContact(other));
	}
	for (auto change : {&MeleeApproachRules::HugeWalk::hero, &MeleeApproachRules::HugeWalk::siegeEngine,
		&MeleeApproachRules::HugeWalk::touching})
	{
		MeleeApproachRules::HugeWalk other = walking;
		other.*change = true;
		EXPECT_FALSE(MeleeApproachRules::finishesWalkToContact(other));
	}
	MeleeApproachRules::HugeWalk notYetMoving = walking;
	notYetMoving.walking = false;
	EXPECT_TRUE(MeleeApproachRules::endsAtContactCell(notYetMoving));
}
