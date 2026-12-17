#include <gtest/gtest.h>

#include "GameLogic/RetailSkirmishBuildRules.h"

TEST(RetailSkirmishBuildRulesTest, HoldsHeroesUntilMidGame)
{
	EXPECT_FALSE(RetailSkirmishBuildRules::shouldRecruitHero(0, false));
	EXPECT_FALSE(RetailSkirmishBuildRules::shouldRecruitHero(0, true));
	EXPECT_FALSE(RetailSkirmishBuildRules::shouldRecruitHero(1, true));
	EXPECT_TRUE(RetailSkirmishBuildRules::shouldRecruitHero(1, false));
	EXPECT_TRUE(RetailSkirmishBuildRules::shouldRecruitHero(2, false));
}

TEST(RetailSkirmishBuildRulesTest, HoldsFortressExpansionsUntilMidGame)
{
	EXPECT_FALSE(RetailSkirmishBuildRules::shouldBuildFortressExpansion(0, 5, 10));
	EXPECT_FALSE(RetailSkirmishBuildRules::shouldBuildFortressExpansion(1, 1, 10));
	EXPECT_FALSE(RetailSkirmishBuildRules::shouldBuildFortressExpansion(1, 2, 1));
	EXPECT_TRUE(RetailSkirmishBuildRules::shouldBuildFortressExpansion(1, 2, 2));
	EXPECT_TRUE(RetailSkirmishBuildRules::shouldBuildFortressExpansion(2, 2, 2));
}

TEST(RetailSkirmishBuildRulesTest, LimitsRushMilitaryBuildingsToOpeningLayout)
{
	EXPECT_EQ(RetailSkirmishBuildRules::desiredStructureCount(0, true, 0, true), 0);
	EXPECT_EQ(RetailSkirmishBuildRules::desiredStructureCount(0, true, 2, true), 2);
	EXPECT_EQ(RetailSkirmishBuildRules::desiredStructureCount(0, false, 0, true), 1);
	EXPECT_EQ(RetailSkirmishBuildRules::desiredStructureCount(1, true, 0, true), 1);
	EXPECT_EQ(RetailSkirmishBuildRules::desiredStructureCount(1, true, 0, false), 0);
}
