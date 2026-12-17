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
}
