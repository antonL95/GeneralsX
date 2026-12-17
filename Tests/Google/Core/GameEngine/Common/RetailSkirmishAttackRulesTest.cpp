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
}
