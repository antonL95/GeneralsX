#include <gtest/gtest.h>

#include "Common/RetailAIKindOf.h"
#include "GameLogic/AttackRetaliationRules.h"

TEST(AttackRetaliationRulesTest, AnIdleRockThrowerPicksOnlyPastTheMinimumRangeOfItsFirstWeapon)
{
	using namespace AttackRetaliationRules;
	const FarThrower giant{true, true, true, true, 200.0f, true, true};
	EXPECT_TRUE(picksPastMinimumRange(giant));
	for (bool FarThrower::* needed : {&FarThrower::freeIdleScan, &FarThrower::mobileUnit, &FarThrower::siegeEngine,
		&FarThrower::monster, &FarThrower::firstWeaponForComputer, &FarThrower::hasCloseThrow})
	{
		FarThrower other = giant;
		other.*needed = false;
		EXPECT_FALSE(picksPastMinimumRange(other));
	}
	FarThrower fists = giant;
	fists.firstWeaponMinimum = 0.0f;
	EXPECT_FALSE(picksPastMinimumRange(fists));
}

TEST(AttackRetaliationRulesTest, OnlyAMobileSiegeMonsterHasItsOtherWeaponsLookedAt)
{
	using namespace AttackRetaliationRules;
	const FarThrower giant{false, true, true, true, 0.0f, false, false};
	EXPECT_TRUE(isMobileSiegeMonster(giant));
	for (bool FarThrower::* needed : {&FarThrower::mobileUnit, &FarThrower::siegeEngine, &FarThrower::monster})
	{
		FarThrower other = giant;
		other.*needed = false;
		EXPECT_FALSE(isMobileSiegeMonster(other));
	}
}

TEST(AttackRetaliationRulesTest, ACloseThrowDoesDamageAndIsOpenToTheComputer)
{
	using namespace AttackRetaliationRules;
	EXPECT_TRUE(isCloseThrow({0.0f, 400.0f, true}));
	EXPECT_FALSE(isCloseThrow({200.0f, 400.0f, true}));
	EXPECT_FALSE(isCloseThrow({0.0f, 0.0f, true}));
	EXPECT_FALSE(isCloseThrow({0.0f, 400.0f, false}));
}

TEST(AttackRetaliationRulesTest, AnEarlyLookKeepsTheRandomDrawForTheNextOne)
{
	using namespace AttackRetaliationRules;
	const MoodCheck early = lookEarly({100u, true}, 20u);
	EXPECT_EQ(20u, early.nextFrame);
	EXPECT_TRUE(early.drawPending);
	EXPECT_FALSE(lookEarly({100u, false}, 20u).drawPending);
}

TEST(AttackRetaliationRulesTest, RetaliationRequiresGeneralAndSpecificAttackAbility)
{
	EXPECT_TRUE(AttackRetaliationRules::canStartRetaliation(true, true));
	EXPECT_FALSE(AttackRetaliationRules::canStartRetaliation(false, true));
	EXPECT_FALSE(AttackRetaliationRules::canStartRetaliation(true, false));
	EXPECT_FALSE(AttackRetaliationRules::canStartRetaliation(false, false));
}

TEST(AttackRetaliationRulesTest, ApproachAndChaseRequireAbilityToAttackExceptForProjectiles)
{
	EXPECT_TRUE(AttackRetaliationRules::canAdvanceTowardTarget(true, false));
	EXPECT_FALSE(AttackRetaliationRules::canAdvanceTowardTarget(false, false));
	EXPECT_TRUE(AttackRetaliationRules::canAdvanceTowardTarget(false, true));
	EXPECT_TRUE(AttackRetaliationRules::canAdvanceTowardTarget(true, true));
}

TEST(AttackRetaliationRulesTest, StancesUnitsAutoAcquireWhenIdle)
{
	EXPECT_TRUE(AttackRetaliationRules::allowsIdleAutoAcquire(true, false));
	EXPECT_TRUE(AttackRetaliationRules::allowsIdleAutoAcquire(false, true));
	EXPECT_TRUE(AttackRetaliationRules::allowsIdleAutoAcquire(true, true));
	EXPECT_FALSE(AttackRetaliationRules::allowsIdleAutoAcquire(false, false));
}

TEST(AttackRetaliationRulesTest, AFreeUnitTakesABuildingUnlessItsAIKindIsArcher)
{
	const auto takes = [](bool flag, bool stances, bool horde, bool archerKind, bool archerAIKind) {
		return AttackRetaliationRules::allowsBuildingAcquire({true, flag, stances, horde, archerKind, archerAIKind});
	};
	for (const bool horde : {false, true})
	{
		for (const bool archerKind : {false, true})
		{
			EXPECT_TRUE(takes(false, true, horde, archerKind, false));
			EXPECT_TRUE(takes(true, false, horde, archerKind, false));
			EXPECT_TRUE(takes(true, true, horde, archerKind, false));
			EXPECT_FALSE(takes(false, false, horde, archerKind, false));
			EXPECT_FALSE(takes(false, true, horde, archerKind, true));
			EXPECT_FALSE(takes(true, false, horde, archerKind, true));
			EXPECT_FALSE(takes(true, true, horde, archerKind, true));
		}
	}
}

TEST(AttackRetaliationRulesTest, AnArcherHordeUnderAnOrderStillTakesBuildingsItsDataNames)
{
	const auto takes = [](bool flag, bool stances, bool horde, bool archerKind, bool archerAIKind) {
		return AttackRetaliationRules::allowsBuildingAcquire({false, flag, stances, horde, archerKind, archerAIKind});
	};
	EXPECT_TRUE(takes(true, true, true, true, true));
	EXPECT_TRUE(takes(true, false, false, false, true));
	EXPECT_TRUE(takes(false, true, true, false, false));
	EXPECT_TRUE(takes(false, true, false, true, true));
	EXPECT_FALSE(takes(false, true, true, true, false));
	EXPECT_FALSE(takes(false, true, true, false, true));
	EXPECT_FALSE(takes(false, false, false, false, false));
}

TEST(AttackRetaliationRulesTest, IdleMobileSiegeWithholdsBuildingInsideMinimumRange)
{
	EXPECT_TRUE(AttackRetaliationRules::rejectsIdleSiegeBuildingInsideMinRange(true, true, false, true, true, false));
	EXPECT_FALSE(AttackRetaliationRules::rejectsIdleSiegeBuildingInsideMinRange(true, true, false, true, true, true));
	EXPECT_FALSE(AttackRetaliationRules::rejectsIdleSiegeBuildingInsideMinRange(false, true, false, true, true, false));
	EXPECT_FALSE(AttackRetaliationRules::rejectsIdleSiegeBuildingInsideMinRange(true, true, false, true, false, false));
	EXPECT_FALSE(AttackRetaliationRules::rejectsIdleSiegeBuildingInsideMinRange(true, true, false, false, true, false));
	EXPECT_FALSE(AttackRetaliationRules::rejectsIdleSiegeBuildingInsideMinRange(true, false, false, true, true, false));
	EXPECT_FALSE(AttackRetaliationRules::rejectsIdleSiegeBuildingInsideMinRange(true, true, true, true, true, false));
}

TEST(AttackRetaliationRulesTest, IdleMobileSiegeStopsBuildingSearchWhenNearestIsInsideMinimumRange)
{
	using Candidate = AttackRetaliationRules::IdleMoodCandidate;
	const Candidate closeAndFarBuildings[] = {{true, false}, {true, true}};
	const Candidate farBuildingOnly[] = {{true, true}};
	const Candidate ramAtCloseBuilding[] = {{true, true}, {true, true}};
	const Candidate unitThenBuilding[] = {{false, false}, {true, true}};

	EXPECT_EQ(AttackRetaliationRules::selectIdleMoodCandidate(true, true, false, true, closeAndFarBuildings, 2), -1);
	EXPECT_EQ(AttackRetaliationRules::selectIdleMoodCandidate(true, true, false, true, farBuildingOnly, 1), 0);
	EXPECT_EQ(AttackRetaliationRules::selectIdleMoodCandidate(true, true, false, true, ramAtCloseBuilding, 2), 0);
	EXPECT_EQ(AttackRetaliationRules::selectIdleMoodCandidate(false, true, false, true, closeAndFarBuildings, 2), 0);
	EXPECT_EQ(AttackRetaliationRules::selectIdleMoodCandidate(true, true, false, true, unitThenBuilding, 2), 0);
}

TEST(AttackRetaliationRules, AnIdleHeroTakesAUnitBeforeABuilding)
{
	struct Scene
	{
		const char* unit;
		const char* building;
		const char* operator()(bool unitsOnly) const { return unitsOnly ? unit : building; }
	};
	const char* const unit = "unit";
	const char* const building = "building";
	EXPECT_EQ(AttackRetaliationRules::idleTarget(true, true, Scene{unit, building}), unit);
	EXPECT_EQ(AttackRetaliationRules::idleTarget(true, true, Scene{nullptr, building}), building);
	EXPECT_EQ(AttackRetaliationRules::idleTarget(true, false, Scene{unit, building}), building);
	EXPECT_EQ(AttackRetaliationRules::idleTarget(false, true, Scene{unit, building}), building);
}

TEST(AttackRetaliationRules, AGuardOfABuildingDoesNotComeBeforeTheBuilding)
{
	constexpr int INFANTRY = 0;
	constexpr int NO_KIND = -1;
	EXPECT_TRUE(AttackRetaliationRules::comesBeforeBuildings(false, INFANTRY));
	EXPECT_TRUE(AttackRetaliationRules::comesBeforeBuildings(false, NO_KIND));
	EXPECT_FALSE(AttackRetaliationRules::comesBeforeBuildings(false, RetailAIKindOf::PATROL));
	EXPECT_FALSE(AttackRetaliationRules::comesBeforeBuildings(true, INFANTRY));
}

TEST(AttackRetaliationRulesTest, ATargetThatCannotBeApproachedIsLeftAloneForOneScan)
{
	AttackRetaliationRules::RefusedTarget refused;
	EXPECT_FALSE(refused.blocks(0, 0));
	EXPECT_FALSE(refused.blocks(74, 200));
	refused.refuse(74, 200, 15);
	EXPECT_TRUE(refused.blocks(74, 200));
	EXPECT_TRUE(refused.blocks(74, 214));
	EXPECT_FALSE(refused.blocks(74, 215));
	EXPECT_FALSE(refused.blocks(75, 201));
}

TEST(AttackRetaliationRulesTest, AfterARefusalTheUnitMarchesOneWholeUpdateBeforeTheNextTry)
{
	for (const unsigned rate : {0u, 1u, 15u})
	{
		AttackRetaliationRules::RefusedTarget refused;
		EXPECT_FALSE(refused.marches(200, true)) << rate;
		refused.refuse(74, 200, rate);
		EXPECT_TRUE(refused.marches(201, false)) << rate;
		EXPECT_FALSE(refused.marches(202, false)) << rate;
	}
}

TEST(AttackRetaliationRulesTest, TheMarchAfterARefusalCountsFromTheFrameItsPathIsThere)
{
	AttackRetaliationRules::RefusedTarget refused;
	refused.refuse(74, 200, 1);
	EXPECT_TRUE(refused.marches(201, true));
	EXPECT_TRUE(refused.marches(202, true));
	EXPECT_TRUE(refused.marches(203, false));
	EXPECT_FALSE(refused.marches(204, true));
	EXPECT_FALSE(refused.marches(205, true));
}

static AttackRetaliationRules::OpenGroundCloak cloakInTheOpen()
{
	AttackRetaliationRules::OpenGroundCloak cloak;
	cloak.cloakModules = 1;
	cloak.aiKind = RetailAIKindOf::HERO;
	cloak.idleFlag = true;
	cloak.stances = true;
	cloak.camouflage = true;
	cloak.startsActive = true;
	cloak.hidesUnitNow = true;
	return cloak;
}

TEST(AttackRetaliationRulesTest, AUnitHiddenByItsOwnOpenGroundCloakStillLooksAround)
{
	using namespace AttackRetaliationRules;
	EXPECT_TRUE(looksAroundWhileCloaked(cloakInTheOpen()));
	for (bool OpenGroundCloak::* needed : {&OpenGroundCloak::idleFlag, &OpenGroundCloak::stances,
		&OpenGroundCloak::camouflage, &OpenGroundCloak::startsActive, &OpenGroundCloak::hidesUnitNow})
	{
		OpenGroundCloak cloak = cloakInTheOpen();
		cloak.*needed = false;
		EXPECT_FALSE(looksAroundWhileCloaked(cloak));
	}
	for (bool OpenGroundCloak::* barred : {&OpenGroundCloak::stealthModule, &OpenGroundCloak::broadcasts,
		&OpenGroundCloak::needsUpgrade, &OpenGroundCloak::needsTrees})
	{
		OpenGroundCloak cloak = cloakInTheOpen();
		cloak.*barred = true;
		EXPECT_FALSE(looksAroundWhileCloaked(cloak));
	}
}

TEST(AttackRetaliationRulesTest, FlyersAndUnitsWithTwoCloaksWaitForTheirOrder)
{
	using namespace AttackRetaliationRules;
	OpenGroundCloak flyer = cloakInTheOpen();
	flyer.aiKind = RetailAIKindOf::FLYERS;
	EXPECT_FALSE(looksAroundWhileCloaked(flyer));
	OpenGroundCloak twoCloaks = cloakInTheOpen();
	twoCloaks.cloakModules = 2;
	EXPECT_FALSE(looksAroundWhileCloaked(twoCloaks));
}

TEST(AttackRetaliationRulesTest, OnlyTheIdleHeroItselfWeighsWholeCirclesNotItsTurret)
{
	using namespace AttackRetaliationRules;
	const TargetScan idleHero{true, true, false, false, false};
	EXPECT_TRUE(weighsWholeCircles(idleHero));
	for (bool TargetScan::* needed : {&TargetScan::idle, &TargetScan::hero})
	{
		TargetScan scan = idleHero;
		scan.*needed = false;
		EXPECT_FALSE(weighsWholeCircles(scan));
	}
	for (bool TargetScan::* excluded : {&TargetScan::retaliating, &TargetScan::attackMove, &TargetScan::independentTurret})
	{
		TargetScan scan = idleHero;
		scan.*excluded = true;
		EXPECT_FALSE(weighsWholeCircles(scan));
	}
}
