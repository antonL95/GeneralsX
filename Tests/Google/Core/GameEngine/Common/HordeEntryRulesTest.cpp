#include <cmath>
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

TEST(HordeEntryRulesTest, ASoldierTouchesTheCitadelBox)
{
	const Point citadel{1500.0f, 1500.0f};
	EXPECT_TRUE(HordeEntryRules::circleOverlapsBox(Point{1557.0f, 1500.0f}, 8.0f, citadel, 1.0f, 0.0f, 49.0f, 49.0f));
	EXPECT_FALSE(HordeEntryRules::circleOverlapsBox(Point{1557.1f, 1500.0f}, 8.0f, citadel, 1.0f, 0.0f, 49.0f, 49.0f));
	EXPECT_TRUE(HordeEntryRules::circleOverlapsBox(Point{1554.6f, 1554.6f}, 8.0f, citadel, 1.0f, 0.0f, 49.0f, 49.0f));
	EXPECT_FALSE(HordeEntryRules::circleOverlapsBox(Point{1555.0f, 1555.0f}, 8.0f, citadel, 1.0f, 0.0f, 49.0f, 49.0f));
}

TEST(HordeEntryRulesTest, TheBoxTurnsWithTheBuilding)
{
	const Point building{0.0f, 0.0f};
	EXPECT_TRUE(HordeEntryRules::circleOverlapsBox(Point{0.0f, 47.0f}, 8.0f, building, 0.0f, 1.0f, 40.0f, 10.0f));
	EXPECT_FALSE(HordeEntryRules::circleOverlapsBox(Point{47.0f, 0.0f}, 8.0f, building, 0.0f, 1.0f, 40.0f, 10.0f));
}

TEST(HordeEntryRulesTest, ASoldierTouchesATowerCylinder)
{
	const Point tower{1500.0f, 1500.0f};
	EXPECT_TRUE(HordeEntryRules::circleOverlapsCircle(Point{1520.0f, 1500.0f}, 8.0f, tower, 12.0f));
	EXPECT_FALSE(HordeEntryRules::circleOverlapsCircle(Point{1520.1f, 1500.0f}, 8.0f, tower, 12.0f));
}

TEST(HordeEntryRulesTest, EachMemberIsPaidItsBountyTimesTheCashBack)
{
	const auto ceil = [](float value) { return std::ceil(value); };
	EXPECT_EQ(HordeEntryRules::memberPayment(8.0f, 2.0f, 1.0f, ceil), 16.0f);
	EXPECT_EQ(HordeEntryRules::memberPayment(16.0f, 2.0f, 1.0f, ceil), 32.0f);
	EXPECT_EQ(HordeEntryRules::memberPayment(0.0f, 2.0f, 1.0f, ceil), 0.0f);
}

TEST(HordeEntryRulesTest, AReservationTakesThePlaceBeforeTheHordeArrives)
{
	EXPECT_TRUE(HordeEntryRules::hasHordePlace(0, 0, 1));
	EXPECT_FALSE(HordeEntryRules::hasHordePlace(0, 1, 1));
	EXPECT_FALSE(HordeEntryRules::hasHordePlace(1, 0, 1));
}

TEST(HordeEntryRulesTest, ReservationsAndHordesInsideShareTheCapacity)
{
	EXPECT_TRUE(HordeEntryRules::hasHordePlace(1, 0, 2));
	EXPECT_FALSE(HordeEntryRules::hasHordePlace(1, 1, 2));
	EXPECT_TRUE(HordeEntryRules::hasHordePlace(3, 3, -1));
}

TEST(HordeEntryRulesTest, ARefusedClickOnAnOwnHordeBuildingBecomesAMove)
{
	EXPECT_TRUE(HordeEntryRules::refusedOrderMovesToBuilding(true, true, true));
	EXPECT_FALSE(HordeEntryRules::refusedOrderMovesToBuilding(false, true, true));
	EXPECT_FALSE(HordeEntryRules::refusedOrderMovesToBuilding(true, false, true));
	EXPECT_FALSE(HordeEntryRules::refusedOrderMovesToBuilding(true, true, false));
}

TEST(HordeEntryRulesTest, PendingMemberIsAdmittedAfterOrderOnceExitFinishes)
{
	EXPECT_FALSE(HordeEntryRules::shouldAdmitPendingMember(false, true));
	EXPECT_FALSE(HordeEntryRules::shouldAdmitPendingMember(false, false));
	EXPECT_FALSE(HordeEntryRules::shouldAdmitPendingMember(true, true));
	EXPECT_TRUE(HordeEntryRules::shouldAdmitPendingMember(true, false));
}

TEST(HordeEntryRulesTest, OnlyAnEnteringMemberWalksThroughTheObstacleItIgnores)
{
	EXPECT_EQ(HordeEntryRules::movementObstacle(true, 7, 0), 7);
	EXPECT_EQ(HordeEntryRules::movementObstacle(false, 7, 0), 0);
	EXPECT_EQ(HordeEntryRules::movementObstacle(true, 0, 0), 0);
}

TEST(HordeEntryRulesTest, AHordeWalksToTheEntryPointAndItsMembersToTheTunnelCentre)
{
	using HordeEntryRules::EnterGoal;
	using HordeEntryRules::enterGoal;
	EXPECT_EQ(enterGoal(false, true, false, true), EnterGoal::WalkPoint);
	EXPECT_EQ(enterGoal(false, true, false, false), EnterGoal::WalkPoint);
	EXPECT_EQ(enterGoal(false, false, true, true), EnterGoal::Centre);
	EXPECT_EQ(enterGoal(false, false, true, false), EnterGoal::Building);
	EXPECT_EQ(enterGoal(false, false, false, true), EnterGoal::Entrance);
	EXPECT_EQ(enterGoal(true, false, false, true), EnterGoal::Entrance);
	EXPECT_EQ(enterGoal(true, true, false, true), EnterGoal::Keep);
	EXPECT_EQ(enterGoal(true, false, false, false), EnterGoal::Keep);
	EXPECT_EQ(enterGoal(false, false, false, false), EnterGoal::Building);
}

TEST(HordeEntryRulesTest, GroundMeleeStepsIncludeMountedMembers)
{
	using HordeEntryRules::usesMeleeSteps;
	EXPECT_TRUE(usesMeleeSteps(true, false, true, true));
	EXPECT_TRUE(usesMeleeSteps(false, true, true, true));
	EXPECT_FALSE(usesMeleeSteps(false, false, true, true));
	EXPECT_FALSE(usesMeleeSteps(false, true, false, true));
	EXPECT_FALSE(usesMeleeSteps(false, true, true, false));
}
