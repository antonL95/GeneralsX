#include <vector>
#include <gtest/gtest.h>

#include "GameLogic/RetailSkirmishAttackRules.h"

namespace
{
using namespace RetailSkirmishAttackRules;

TEST(RetailSkirmishAttackRulesTest, AddsEnemyStartFallbackOnlyWithoutVisibleEnemyStructures)
{
	EXPECT_TRUE(shouldAddEnemyStartCandidate(false, true));
	EXPECT_FALSE(shouldAddEnemyStartCandidate(false, false));
	EXPECT_FALSE(shouldAddEnemyStartCandidate(true, true));
	EXPECT_FALSE(shouldAddEnemyStartCandidate(true, false));

	EXPECT_EQ(enemyStartMinFrame(0), 0u);
	EXPECT_EQ(enemyStartMinFrame(1300), 780u);
	EXPECT_EQ(enemyStartMinFrame(1400), 840u);
	EXPECT_FALSE(shouldAddEnemyStartCandidate(false, true, 779, 1300));
	EXPECT_TRUE(shouldAddEnemyStartCandidate(false, true, 780, 1300));
	EXPECT_TRUE(shouldAddEnemyStartCandidate(false, true, 10, 1300, false));
	EXPECT_FALSE(shouldAddEnemyStartCandidate(false, true, 839, 1400));
	EXPECT_TRUE(shouldAddEnemyStartCandidate(false, true, 840, 1400));
}

TEST(RetailSkirmishAttackRulesTest, DropsEnemyStartTargetWhenOpponentLostTeamGoneOrStructureVisible)
{
	EXPECT_FALSE(shouldDropEnemyStartTarget(false, true, true, true));
	EXPECT_FALSE(shouldDropEnemyStartTarget(true, false, false, false));
	EXPECT_TRUE(shouldDropEnemyStartTarget(true, true, false, false));
	EXPECT_TRUE(shouldDropEnemyStartTarget(true, false, true, false));
	EXPECT_TRUE(shouldDropEnemyStartTarget(true, false, false, true));
}

TEST(RetailSkirmishAttackRulesTest, RecruitsHeroesForEnemyStructureEnemyStartAndDefenseSlots)
{
	EXPECT_TRUE(shouldRecruitHeroesForTarget(true, false));
	EXPECT_TRUE(shouldRecruitHeroesForTarget(false, true));
	EXPECT_FALSE(shouldRecruitHeroesForTarget(false, false));
}

TEST(RetailSkirmishAttackRulesTest, ClearsExpiredSlotImmediatelyWhileCappingTeamsPerTarget)
{
	EXPECT_FALSE(shouldClearTargetSlot(false, false));
	EXPECT_TRUE(shouldClearTargetSlot(true, false));
	EXPECT_TRUE(shouldClearTargetSlot(false, true));
	EXPECT_TRUE(shouldClearTargetSlot(true, true));

	EXPECT_TRUE(canAcceptCandidateTeams(0, 1));
	EXPECT_FALSE(canAcceptCandidateTeams(1, 1));
	EXPECT_TRUE(canAcceptCandidateTeams(3, 7));
	EXPECT_FALSE(canAcceptCandidateTeams(7, 7));
}

TEST(RetailSkirmishAttackRulesTest, CapsRushAttackWavesAndKeepsHomeDefenseReserve)
{
	EXPECT_EQ(rushAttackMinReadyUnits(0, 3), 5);
	EXPECT_EQ(rushAttackMinReadyUnits(1, 3), 3);
	EXPECT_EQ(rushAttackMinReadyUnits(0, 3, false), 3);

	EXPECT_EQ(rushAttackRecruitCap(0, 0, 0), 0);
	EXPECT_EQ(rushAttackRecruitCap(2, 0, 0), 0);
	EXPECT_EQ(rushAttackRecruitCap(3, 0, 0), 0);
	EXPECT_EQ(rushAttackRecruitCap(4, 0, 0), 0);
	EXPECT_EQ(rushAttackRecruitCap(5, 0, 0), 3);
	EXPECT_EQ(rushAttackRecruitCap(6, 0, 0), 4);
	EXPECT_EQ(rushAttackRecruitCap(7, 0, 0), 5);
	EXPECT_EQ(rushAttackRecruitCap(12, 0, 0), 5);
	EXPECT_EQ(rushAttackRecruitCap(12, 0, 4), 4);
	EXPECT_EQ(rushAttackRecruitCap(4, 0, 6), 0);
	EXPECT_EQ(rushAttackRecruitCap(5, 0, 6), 3);
	EXPECT_EQ(rushAttackRecruitCap(12, 1, 0), 12);
	EXPECT_EQ(rushAttackRecruitCap(12, 1, 6), 6);
	EXPECT_EQ(rushAttackRecruitCap(12, 0, 0, false), 12);
	EXPECT_EQ(rushAttackRecruitCap(2, 0, 0, false), 2);
}

TEST(RetailSkirmishAttackRulesTest, EnforcesAttackWaveCooldownByPhase)
{
	EXPECT_EQ(attackWaveCooldownFrames(0), 250u);
	EXPECT_EQ(attackWaveCooldownFrames(1), 250u);
	EXPECT_EQ(attackWaveCooldownFrames(2), 250u);

	EXPECT_TRUE(canLaunchAttackWave(800, 0, 0));
	EXPECT_FALSE(canLaunchAttackWave(1049, 800, 0));
	EXPECT_TRUE(canLaunchAttackWave(1049, 800, 0, false));
	EXPECT_TRUE(canLaunchAttackWave(1050, 800, 0));
	EXPECT_FALSE(canLaunchAttackWave(1549, 1300, 1));
	EXPECT_TRUE(canLaunchAttackWave(1550, 1300, 1));
	EXPECT_FALSE(canLaunchAttackWave(700, 800, 0));
}

TEST(RetailSkirmishAttackRulesTest, ExcludesShipsFromLandAttackWaves)
{
	EXPECT_TRUE(isLandAttackWaveUnit(false));
	EXPECT_FALSE(isLandAttackWaveUnit(true));
}

TEST(RetailSkirmishAttackRulesTest, ScoreAndDistanceStillPickTheWinner)
{
	EXPECT_TRUE(replacesCombatTarget(7.5f, 7.5f, 400.0f, 400.0f));
	EXPECT_TRUE(replacesCombatTarget(8.0f, 7.5f, 900.0f, 400.0f));
	EXPECT_FALSE(replacesCombatTarget(7.0f, 7.5f, 100.0f, 400.0f));
	EXPECT_FALSE(replacesCombatTarget(7.0f, 7.0f, 900.0f, 400.0f));
}

TEST(RetailSkirmishAttackRulesTest, TwinsAreOrderedByPlaceWhateverComesFirst)
{
	struct Building { float y; };
	Building lower{1300.0f}, middle{1500.0f}, upper{1700.0f};
	int placed = 0;
	const auto placeOf = [&placed](const Building& building)
	{
		++placed;
		return targetPlace(1675.0f, building.y, 65.0f, 0.0f, 0.0f, 4000.0f, 4000.0f);
	};
	Building* chosen = &upper;
	TwinChoice none;
	none.offer(chosen, &upper, placeOf);
	EXPECT_EQ(placed, 0);
	EXPECT_EQ(chosen, &upper);
	TwinChoice pair;
	pair.offer(chosen, &upper, placeOf);
	pair.offer(chosen, &lower, placeOf);
	EXPECT_EQ(chosen, &lower);
	EXPECT_EQ(placed, 2);
	Building* first = &lower;
	TwinChoice forward;
	for (Building* twin : {&lower, &middle, &upper})
		forward.offer(first, twin, placeOf);
	Building* last = &upper;
	TwinChoice backward;
	for (Building* twin : {&upper, &middle, &lower})
		backward.offer(last, twin, placeOf);
	EXPECT_EQ(first, &middle);
	EXPECT_EQ(last, &middle);
}

TEST(RetailSkirmishAttackRulesTest, ATwinTakesOverOnlyWhenNoOtherTargetIsNearerOrWorthMore)
{
	struct Target { float x; float y; float radius; float distance; float score; };
	Target east{1400.0f, 1200.0f, 85.0f, 110.0f, 6.0f};
	Target south{1200.0f, 1000.0f, 85.0f, 160.0f, 5.5f};
	const auto placeOf = [](const Target& target)
	{
		return targetPlace(target.x, target.y, target.radius, 0.0f, 0.0f, 4000.0f, 4000.0f);
	};
	const auto choose = [&](const Target& other)
	{
		Target* chosen = &east;
		TwinChoice choice;
		choice.offer(chosen, &south, placeOf);
		return settleTwin(&east, chosen, [&](const Target& twin)
		{
			return comesBeforeTwin(other.distance, twin.distance, other.score, twin.score);
		});
	};
	EXPECT_EQ(choose({1030.0f, 1200.0f, 30.0f, 130.0f, 5.8f}), &east);
	EXPECT_EQ(choose({1030.0f, 1200.0f, 30.0f, 159.0f, 1.0f}), &east);
	EXPECT_EQ(choose({900.0f, 1200.0f, 30.0f, 260.0f, 5.8f}), &east);
	EXPECT_EQ(choose({900.0f, 1200.0f, 30.0f, 260.0f, 4.5f}), &south);
	EXPECT_EQ(choose({1010.0f, 1200.0f, 30.0f, 160.0f, 5.5f}), &south);
}

TEST(RetailSkirmishAttackRulesTest, BetweenTwoEqualBuildingsTheOneOnTheCoarserMapSplitIsTaken)
{
	const auto takesUpper = [](float middle, float radius)
	{
		const auto at = [&](float y) { return targetPlace(1675.0f, y, radius, 0.0f, 0.0f, 4000.0f, 4000.0f); };
		return at(middle + 200.0f).precedes(at(middle - 200.0f));
	};
	for (const float middle : {1300.0f, 1350.0f, 1750.0f, 1800.0f, 1850.0f, 2300.0f, 2750.0f, 2800.0f, 2850.0f, 3300.0f})
		EXPECT_TRUE(takesUpper(middle, 65.0f)) << middle;
	for (const float middle : {1400.0f, 1450.0f, 1500.0f, 1550.0f, 1600.0f, 1650.0f, 1700.0f, 1900.0f, 1950.0f, 2000.0f,
		2050.0f, 2100.0f, 2150.0f, 2200.0f, 2250.0f, 2500.0f, 2650.0f, 2700.0f, 2900.0f, 3100.0f})
		EXPECT_FALSE(takesUpper(middle, 65.0f)) << middle;
	for (const float middle : {1300.0f, 2300.0f, 3300.0f})
		EXPECT_TRUE(takesUpper(middle, 30.0f)) << middle;
	for (const float middle : {1500.0f, 1700.0f, 1900.0f, 2100.0f, 2500.0f, 2700.0f, 2900.0f, 3100.0f})
		EXPECT_FALSE(takesUpper(middle, 30.0f)) << middle;
}

TEST(RetailSkirmishAttackRulesTest, OnTheSameSplitTheLowerCoordinateIsTaken)
{
	const TargetPlace low{3, 100.0f, 900.0f};
	const TargetPlace high{3, 200.0f, 100.0f};
	EXPECT_TRUE(low.precedes(high));
	EXPECT_FALSE(high.precedes(low));
	EXPECT_FALSE(low.precedes(low));
	EXPECT_TRUE((TargetPlace{3, 100.0f, 800.0f}.precedes(low)));
	EXPECT_TRUE((TargetPlace{0, 900.0f, 900.0f}.precedes(low)));
}
}

namespace
{
constexpr float BARRACKS_RADIUS = 85.2f;
constexpr float TOWER_RADIUS = 30.0f;
constexpr float SOLDIER_RADIUS = 8.0f;
constexpr float STRUCTURE_VALUE = 100.0f;
constexpr float INFANTRY_VALUE = 400.0f;
constexpr float DISTANCE_SCALE = 100.0f;

RetailSkirmishAttackRules::HeroCandidate candidate(float center, float radius, float value, float y = 0.0f)
{
	return {1, value, center - radius, {0, y, 0.0f}};
}

int choiceOf(const std::vector<RetailSkirmishAttackRules::HeroCandidate>& offered)
{
	int chosen = -1;
	for (int i = 0; i < static_cast<int>(offered.size()); ++i)
		if (RetailSkirmishAttackRules::heroPrefers(offered[i], chosen < 0 ? nullptr : &offered[chosen], DISTANCE_SCALE))
			chosen = i;
	return chosen;
}
}

TEST(RetailSkirmishAttackRulesTest, IdleHeroWeighsABattleTowerAgainstABarracksByTheirWholeCircles)
{
	const auto barracks = candidate(240.0f, BARRACKS_RADIUS, STRUCTURE_VALUE);
	for (const float nearer : {130.0f, 145.0f, 152.0f})
	{
		EXPECT_EQ(choiceOf({candidate(240.0f - nearer, TOWER_RADIUS, 0.0f), barracks}), 1) << nearer;
		EXPECT_EQ(choiceOf({barracks, candidate(240.0f - nearer, TOWER_RADIUS, 0.0f)}), 0) << nearer;
	}
	for (const float nearer : {158.0f, 165.0f, 180.0f})
	{
		EXPECT_EQ(choiceOf({candidate(240.0f - nearer, TOWER_RADIUS, 0.0f), barracks}), 0) << nearer;
		EXPECT_EQ(choiceOf({barracks, candidate(240.0f - nearer, TOWER_RADIUS, 0.0f)}), 1) << nearer;
	}
}

TEST(RetailSkirmishAttackRulesTest, IdleHeroTakesTheSoldierBehindANearerBarracks)
{
	EXPECT_EQ(choiceOf({candidate(130.0f, BARRACKS_RADIUS, STRUCTURE_VALUE),
		candidate(170.0f, SOLDIER_RADIUS, INFANTRY_VALUE)}), 1);
}

TEST(RetailSkirmishAttackRulesTest, IdleHeroNeverTakesAPatrolOrATargetWithoutPriority)
{
	const auto patrol = candidate(110.0f, SOLDIER_RADIUS, RetailSkirmishAttackRules::NEVER_CHOSEN);
	EXPECT_EQ(choiceOf({patrol}), -1);
	EXPECT_EQ(choiceOf({patrol, candidate(200.0f, BARRACKS_RADIUS, STRUCTURE_VALUE)}), 1);
	auto worthless = candidate(50.0f, SOLDIER_RADIUS, INFANTRY_VALUE);
	worthless.priority = 0;
	EXPECT_EQ(choiceOf({worthless}), -1);
}

TEST(RetailSkirmishAttackRulesTest, IdleHeroSettlesAnEqualScoreByThePlaceOnTheMapBeforeTheDistance)
{
	const auto north = candidate(200.0f, 50.0f, 100.0f, 900.0f);
	const auto south = candidate(250.0f, 0.0f, 200.0f, 300.0f);
	EXPECT_EQ(choiceOf({north, south}), 1);
	EXPECT_EQ(choiceOf({south, north}), 0);
	EXPECT_EQ(choiceOf({candidate(250.0f, 0.0f, 200.0f), candidate(200.0f, 50.0f, 100.0f)}), 1);
}

TEST(RetailSkirmishAttackRulesTest, IdleHeroHigherPriorityOutweighsNearness)
{
	auto valued = candidate(300.0f, SOLDIER_RADIUS, INFANTRY_VALUE);
	valued.priority = 10;
	EXPECT_EQ(choiceOf({candidate(50.0f, SOLDIER_RADIUS, INFANTRY_VALUE), valued}), 1);
}

TEST(RetailSkirmishAttackRulesTest, UnitsWithoutAKindCountAsHeroStructureOrInfantry)
{
	using namespace RetailSkirmishAttackRules;
	EXPECT_EQ(idleHeroKind(-1), RetailAIKindOf::HERO);
	EXPECT_EQ(idleHeroKind(RetailAIKindOf::ARCHER), RetailAIKindOf::ARCHER);
	EXPECT_EQ(idleHeroTargetKind(-1, true), RetailAIKindOf::STRUCTURE);
	EXPECT_EQ(idleHeroTargetKind(-1, false), RetailAIKindOf::INFANTRY);
	EXPECT_EQ(idleHeroTargetKind(RetailAIKindOf::PATROL, false), RetailAIKindOf::PATROL);
}
