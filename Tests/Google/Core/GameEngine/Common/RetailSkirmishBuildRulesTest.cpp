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
	EXPECT_EQ(RetailSkirmishBuildRules::desiredStructureCount(0, true, 0, 2, true), 0);
	EXPECT_EQ(RetailSkirmishBuildRules::desiredStructureCount(0, true, 2, 3, true), 2);
	EXPECT_EQ(RetailSkirmishBuildRules::desiredStructureCount(0, false, 0, 0, true), 1);
	EXPECT_EQ(RetailSkirmishBuildRules::desiredStructureCount(1, true, 0, 0, true), 2);
	EXPECT_EQ(RetailSkirmishBuildRules::desiredStructureCount(1, true, 0, 3, true), 3);
	EXPECT_EQ(RetailSkirmishBuildRules::desiredStructureCount(1, true, 0, 5, true), 3);
	EXPECT_EQ(RetailSkirmishBuildRules::desiredStructureCount(1, true, 0, 2, false), 0);
}

TEST(RetailSkirmishBuildRulesTest, FallsBackToCheaperUnitOnlyWhenArmyIsNeeded)
{
	EXPECT_TRUE(RetailSkirmishBuildRules::shouldFallBackToCheaperUnit(true));
	EXPECT_FALSE(RetailSkirmishBuildRules::shouldFallBackToCheaperUnit(false));
}

TEST(RetailSkirmishBuildRulesTest, ScalesPostRushFarmCapFromMinimumFarms)
{
	EXPECT_EQ(RetailSkirmishBuildRules::farmPhaseCap(0, 9, 20), 9);
	EXPECT_EQ(RetailSkirmishBuildRules::farmPhaseCap(1, 9, 20), 11);
	EXPECT_EQ(RetailSkirmishBuildRules::farmPhaseCap(2, 9, 20), 13);
	EXPECT_EQ(RetailSkirmishBuildRules::farmPhaseCap(1, 4, 20), 7);
	EXPECT_EQ(RetailSkirmishBuildRules::farmPhaseCap(2, 4, 20), 10);
	EXPECT_EQ(RetailSkirmishBuildRules::farmPhaseCap(1, 9, 6), 6);
}

TEST(RetailSkirmishBuildRulesTest, TrainsAdditionalPortersInMidGameUpToFour)
{
	EXPECT_TRUE(RetailSkirmishBuildRules::shouldTrainDozer(0, 0, 0));
	EXPECT_FALSE(RetailSkirmishBuildRules::shouldTrainDozer(0, 1, 0));
	EXPECT_FALSE(RetailSkirmishBuildRules::shouldTrainDozer(0, 2, 0));
	EXPECT_TRUE(RetailSkirmishBuildRules::shouldTrainDozer(1, 2, 0));
	EXPECT_TRUE(RetailSkirmishBuildRules::shouldTrainDozer(1, 3, 0));
	EXPECT_FALSE(RetailSkirmishBuildRules::shouldTrainDozer(1, 4, 0));
	EXPECT_FALSE(RetailSkirmishBuildRules::shouldTrainDozer(1, 2, 1));
}
