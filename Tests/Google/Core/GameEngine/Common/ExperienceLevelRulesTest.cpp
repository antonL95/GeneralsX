#include <gtest/gtest.h>

#include "GameLogic/ExperienceLevelRules.h"

using ExperienceLevelRules::Candidate;

TEST(ExperienceLevelRulesTest, FirstLevelIsTheLowestRequirementAboveZero)
{
	const std::vector<Candidate> levels = {{3, false, false}, {1, false, false}, {2, false, false}};
	const auto first = ExperienceLevelRules::firstLevel(levels, true);
	ASSERT_TRUE(first.has_value());
	EXPECT_EQ(*first, 1u);
}

TEST(ExperienceLevelRulesTest, ZeroRequirementIsNeverTheFirstLevel)
{
	const std::vector<Candidate> levels = {{0, false, false}, {5, false, false}};
	const auto first = ExperienceLevelRules::firstLevel(levels, true);
	ASSERT_TRUE(first.has_value());
	EXPECT_EQ(*first, 1u);
	EXPECT_FALSE(ExperienceLevelRules::firstLevel({{0, false, false}}, true).has_value());
}

TEST(ExperienceLevelRulesTest, TiesKeepTheFirstDeclaredLevel)
{
	const std::vector<Candidate> levels = {{1, false, false}, {1, false, false}};
	const auto first = ExperienceLevelRules::firstLevel(levels, true);
	ASSERT_TRUE(first.has_value());
	EXPECT_EQ(*first, 0u);
}

TEST(ExperienceLevelRulesTest, GameModeFiltersLevels)
{
	const std::vector<Candidate> levels = {{1, true, false}, {1, false, true}};
	EXPECT_EQ(ExperienceLevelRules::firstLevel(levels, true), std::optional<std::size_t>(1));
	EXPECT_EQ(ExperienceLevelRules::firstLevel(levels, false), std::optional<std::size_t>(0));
}

TEST(ExperienceLevelRulesTest, NextLevelSkipsReachedRequirements)
{
	const std::vector<Candidate> levels = {{1, false, false}, {4, false, false}, {2, false, false}};
	EXPECT_EQ(ExperienceLevelRules::nextLevel(levels, 1, true), std::optional<std::size_t>(2));
	EXPECT_FALSE(ExperienceLevelRules::nextLevel(levels, 4, true).has_value());
}

TEST(ExperienceLevelRulesTest, ProgressUsesTheCurrentLevelAsItsOrigin)
{
	EXPECT_FLOAT_EQ(ExperienceLevelRules::progress(75.0f, 50, 150), 0.25f);
	EXPECT_FLOAT_EQ(ExperienceLevelRules::progress(25.0f, 50, 150), 0.0f);
	EXPECT_FLOAT_EQ(ExperienceLevelRules::progress(175.0f, 50, 150), 1.0f);
	EXPECT_FLOAT_EQ(ExperienceLevelRules::progress(75.0f, 50, 50), 1.0f);
}

TEST(ExperienceLevelRulesTest, CombineUnpauseRankTakesLowestPositiveRank)
{
	int rank = 0;
	rank = ExperienceLevelRules::combineUnpauseRank(rank, 1);
	rank = ExperienceLevelRules::combineUnpauseRank(rank, 5);
	EXPECT_EQ(rank, 1);

	int rankReversed = 0;
	rankReversed = ExperienceLevelRules::combineUnpauseRank(rankReversed, 5);
	rankReversed = ExperienceLevelRules::combineUnpauseRank(rankReversed, 1);
	EXPECT_EQ(rankReversed, 1);

	int rankWithNonLevel = 0;
	rankWithNonLevel = ExperienceLevelRules::combineUnpauseRank(rankWithNonLevel, 5);
	rankWithNonLevel = ExperienceLevelRules::combineUnpauseRank(rankWithNonLevel, 0);
	EXPECT_EQ(rankWithNonLevel, 5);
}
