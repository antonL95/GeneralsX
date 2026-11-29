#include "GameLogic/RetailStrategicChoice.h"

#include <gtest/gtest.h>

using RetailStrategicChoice::choose;
using RetailStrategicChoice::needsRoll;

TEST(RetailStrategicChoice, EmptyListHasNoChoice)
{
	EXPECT_EQ(choose({}, 1), -1);
}

TEST(RetailStrategicChoice, SingleCandidateNeedsNoRoll)
{
	EXPECT_FALSE(needsRoll({{3, 900.0f}}));
	EXPECT_EQ(choose({{3, 900.0f}}, 1), 3);
}

TEST(RetailStrategicChoice, NearestWinsOnAHighRoll)
{
	EXPECT_TRUE(needsRoll({{2, 4000.0f}, {5, 1500.0f}}));
	EXPECT_EQ(choose({{2, 4000.0f}, {5, 1500.0f}, {7, 2000.0f}}, 51), 5);
	EXPECT_EQ(choose({{2, 4000.0f}, {5, 1500.0f}, {7, 2000.0f}}, 100), 5);
}

TEST(RetailStrategicChoice, SecondNearestWinsOnALowRollWithinTheMargin)
{
	EXPECT_EQ(choose({{2, 4000.0f}, {5, 1500.0f}, {7, 2000.0f}}, 50), 7);
	EXPECT_EQ(choose({{2, 4000.0f}, {5, 1500.0f}, {7, 2500.0f}}, 1), 7);
}

TEST(RetailStrategicChoice, SecondNearestBeyondTheMarginLoses)
{
	EXPECT_EQ(choose({{2, 1500.0f}, {5, 2500.5f}}, 1), 2);
}

TEST(RetailStrategicChoice, EqualScoresKeepPlayerOrder)
{
	EXPECT_EQ(choose({{6, 0.0f}, {1, 0.0f}, {4, 0.0f}}, 100), 6);
	EXPECT_EQ(choose({{6, 0.0f}, {1, 0.0f}, {4, 0.0f}}, 1), 1);
}
