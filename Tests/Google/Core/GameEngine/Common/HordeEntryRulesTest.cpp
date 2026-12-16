#include <gtest/gtest.h>

#include "GameLogic/HordeEntryRules.h"

namespace
{
struct Point
{
	float x = 0.0f;
	float y = 0.0f;
	float z = 0.0f;
};
}

TEST(HordeEntryRulesTest, WalkGoalIsTheEntryOffsetFromTheBuilding)
{
	const Point citadel = HordeEntryRules::walkGoal(Point{1500.0f, 1500.0f}, 1.0f, 0.0f, Point{125.0f, 0.0f});
	EXPECT_FLOAT_EQ(citadel.x, 1625.0f);
	EXPECT_FLOAT_EQ(citadel.y, 1500.0f);
	const Point tower = HordeEntryRules::walkGoal(Point{1500.0f, 1500.0f}, 1.0f, 0.0f, Point{50.0f, 0.0f});
	EXPECT_FLOAT_EQ(tower.x, 1550.0f);
	EXPECT_FLOAT_EQ(tower.y, 1500.0f);
}

TEST(HordeEntryRulesTest, WalkGoalTurnsWithTheBuilding)
{
	const Point quarter = HordeEntryRules::walkGoal(Point{100.0f, 200.0f}, 0.0f, 1.0f, Point{50.0f, 10.0f});
	EXPECT_FLOAT_EQ(quarter.x, 90.0f);
	EXPECT_FLOAT_EQ(quarter.y, 250.0f);
}

TEST(HordeEntryRulesTest, ArrivalIsAtThePointItself)
{
	const Point goal{1625.0f, 1500.0f};
	EXPECT_TRUE(HordeEntryRules::hasArrived(goal, goal));
	EXPECT_TRUE(HordeEntryRules::hasArrived(Point{1624.11f, 1500.0f}, goal));
	EXPECT_FALSE(HordeEntryRules::hasArrived(Point{1623.33f, 1500.0f}, goal));
}
