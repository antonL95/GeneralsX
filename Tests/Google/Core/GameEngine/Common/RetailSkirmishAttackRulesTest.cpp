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

TEST(RetailSkirmishAttackRulesTest, TakesTheFirstScannedOfTwoEquallyGoodAndDistantTargets)
{
	EXPECT_TRUE(replacesCombatTarget(7.5f, 7.5f, 400.0f, 400.0f));
	EXPECT_TRUE(replacesCombatTarget(8.0f, 7.5f, 900.0f, 400.0f));
	EXPECT_FALSE(replacesCombatTarget(7.0f, 7.5f, 100.0f, 400.0f));
	EXPECT_FALSE(replacesCombatTarget(7.0f, 7.0f, 900.0f, 400.0f));
}
}
