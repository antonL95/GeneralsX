#include "GameLogic/GuardStepAside.h"

#include <gtest/gtest.h>

namespace
{
using GuardStepAside::Claim;
using GuardStepAside::Ground;
using GuardStepAside::Point;
using GuardStepAside::Request;

constexpr PathfindReachRules::Footprint FOOT_GUARD = {1, false};

struct MaskRow
{
	int y;
	int first;
	int last;
};

const std::vector<MaskRow> PAVILLION_AT_2775_3100 = {
	{302, 273, 280}, {303, 272, 282}, {304, 271, 283}, {305, 270, 283}, {306, 270, 284}, {307, 269, 284},
	{308, 269, 284}, {309, 269, 285}, {310, 269, 285}, {311, 269, 284}, {312, 269, 284}, {313, 270, 284},
	{314, 270, 283}, {315, 271, 283}, {316, 272, 282}, {317, 273, 280},
};

const std::vector<MaskRow> PAVILLION_AT_2780_3100 = {
	{302, 274, 280}, {303, 272, 282}, {304, 271, 283}, {305, 271, 284}, {306, 270, 284}, {307, 270, 285},
	{308, 269, 285}, {309, 269, 285}, {310, 269, 285}, {311, 269, 285}, {312, 270, 285}, {313, 270, 284},
	{314, 271, 284}, {315, 271, 283}, {316, 272, 282}, {317, 274, 281},
};

const std::vector<MaskRow> OUTPOST_AT_1600_2700 = {
	{265, 155, 164}, {266, 155, 164}, {267, 155, 164}, {268, 155, 164}, {269, 155, 164}, {270, 155, 164},
	{271, 155, 164}, {272, 155, 164}, {273, 155, 164}, {274, 155, 164}, {275, 155, 164}, {276, 157, 162},
	{277, 157, 162},
};

const std::vector<MaskRow> ENEMY_BARRACKS_AT_1675_1900 = {
	{182, 164, 171}, {183, 164, 171}, {184, 164, 171}, {185, 164, 171}, {186, 164, 171}, {187, 164, 171},
	{188, 164, 171}, {189, 164, 171}, {190, 164, 171}, {191, 164, 171}, {192, 164, 171}, {193, 163, 171},
	{194, 163, 171}, {195, 163, 165},
};

std::vector<MaskRow> moved(std::vector<MaskRow> mask, int x, int y)
{
	for (MaskRow& row : mask)
		row = {row.y + y, row.first + x, row.last + x};
	return mask;
}

auto groundWith(const std::vector<MaskRow>& mask)
{
	return [&mask](int x, int y)
	{
		for (const MaskRow& row : mask)
			if (row.y == y && x >= row.first && x <= row.last)
				return GuardStepAside::groundOf({.obstacle = true});
		return Ground::Open;
	};
}

Request request(Point guard, Point newborn, std::vector<Point> claims = {})
{
	Request result{guard, FOOT_GUARD, newborn, FOOT_GUARD, {}};
	for (const Point& claim : claims)
		result.claims.push_back({GuardStepAside::cellAt(claim), FOOT_GUARD});
	return result;
}

void expectGoal(const Request& asked, const std::vector<MaskRow>& mask, Point goal)
{
	const auto way = GuardStepAside::findWay(asked, groundWith(mask));
	ASSERT_FALSE(way.empty());
	const Point end = GuardStepAside::restingPoint(way.back(), FOOT_GUARD);
	EXPECT_FLOAT_EQ(end.x, goal.x);
	EXPECT_FLOAT_EQ(end.y, goal.y);
}
}

TEST(GuardStepAsideTest, StepsAsideOnOpenGroundLikeTheRecordedGuards)
{
	const std::vector<MaskRow> open;
	expectGoal(request({375.2181f, 3087.8074f}, {375.0f, 3091.0f}), open, {370.5f, 3060.5f});
	expectGoal(request({375.2727f, 3087.0093f}, {375.0f, 3091.0f}, {{370.5f, 3060.5f}}), open, {350.5f, 3080.5f});
	expectGoal(request({374.1285f, 3081.5007f}, {375.0f, 3091.0f}, {{350.5f, 3080.5f}}), open, {370.5f, 3060.5f});
}

TEST(GuardStepAsideTest, TakesTheRecordedSideOfTheGoblinCaveBesideASolidTower)
{
	const std::vector<MaskRow> tower = {
		{107, 165, 169}, {108, 164, 170}, {109, 164, 170}, {110, 164, 170}, {111, 164, 170}, {112, 165, 169},
	};
	expectGoal(request({1633.9999f, 1100.0581f}, {1620.0f, 1100.0f}), tower, {1620.5f, 1120.5f});
}

TEST(GuardStepAsideTest, KeepsOffTheGoalOfASibling)
{
	const std::vector<MaskRow> open;
	expectGoal(request({1600.0249f, 2687.0002f}, {1600.0f, 2691.0f}, {{1600.5f, 2660.5f}}), open, {1580.5f, 2680.5f});
}

TEST(GuardStepAsideTest, LeavesASolidPavillionLikeTheRecordedGuards)
{
	const Point exit{2775.0f, 3100.0f};
	expectGoal(request({2775.0979f, 3096.8015f}, exit), PAVILLION_AT_2775_3100, {2710.5f, 3020.5f});
	expectGoal(request({2775.0979f, 3096.8015f}, exit, {{2710.5f, 3020.5f}}), PAVILLION_AT_2775_3100, {2830.5f, 3020.5f});
	expectGoal(request({2773.3606f, 3090.6418f}, exit, {{2830.5f, 3020.5f}}), PAVILLION_AT_2775_3100, {2710.5f, 3020.5f});
}

TEST(GuardStepAsideTest, FollowsTheOutlineOfThePavillionFiveUnitsFurtherEast)
{
	const Point exit{2780.0f, 3100.0f};
	expectGoal(request({2780.009f, 3096.8f}, exit), PAVILLION_AT_2780_3100, {2840.5f, 3030.5f});
	expectGoal(request({2780.009f, 3096.8f}, exit, {{2840.5f, 3030.5f}}), PAVILLION_AT_2780_3100, {2830.5f, 3010.5f});
}

TEST(GuardStepAsideTest, LeavesASolidOutpostLikeTheRecordedGuards)
{
	const Point exit{1600.0f, 2691.0f};
	expectGoal(request({1600.0199f, 2687.8f}, exit), OUTPOST_AT_1600_2700, {1600.5f, 2640.5f});
	expectGoal(request({1600.0249f, 2687.0002f}, exit, {{1600.5f, 2640.5f}}), OUTPOST_AT_1600_2700, {1620.5f, 2640.5f});
}

TEST(GuardStepAsideTest, CrossesTheEnemyBarracksBesideThePavillionLikeTheRecordedGuard)
{
	const std::vector<MaskRow> pavillion = moved(PAVILLION_AT_2780_3100, -118, -120);
	std::vector<MaskRow> bothBuildings = pavillion;
	bothBuildings.insert(bothBuildings.end(), ENEMY_BARRACKS_AT_1675_1900.begin(), ENEMY_BARRACKS_AT_1675_1900.end());
	const Point recordedGoal{1670.5f, 1960.5f};
	const Request second = request({1600.0f, 1896.8f}, {1600.0f, 1900.0f}, {{1540.5f, 1820.5f}});
	expectGoal(second, bothBuildings, recordedGoal);

	const auto barracksBarred = [&](int x, int y)
	{
		return groundWith(ENEMY_BARRACKS_AT_1675_1900)(x, y) == Ground::Building ? Ground::Barrier : groundWith(pavillion)(x, y);
	};
	const auto detour = GuardStepAside::findWay(second, barracksBarred);
	ASSERT_FALSE(detour.empty());
	EXPECT_NE(detour.back(), GuardStepAside::cellAt(recordedGoal));
}

TEST(GuardStepAsideTest, NeverCrossesAWallOrAClosedGate)
{
	const auto pocket = [](int x, int y)
	{
		return std::max(std::abs(x - 100), std::abs(y - 100)) == 2 ? Ground::Barrier : Ground::Open;
	};
	EXPECT_TRUE(GuardStepAside::findWay(request({1005.0f, 1005.0f}, {1005.0f, 1009.0f}), pocket).empty());
}

TEST(GuardStepAsideTest, WalksThroughAnOpenGateButNeverRestsInIt)
{
	const Ground gate = GuardStepAside::groundOf({.obstacle = true, .wallOrGate = true, .passable = true});
	const auto gateAhead = [gate](int x, int y)
	{
		if (std::abs(y - 100) > 1)
			return Ground::Closed;
		return x > 100 && x < 110 ? gate : Ground::Open;
	};
	const auto way = GuardStepAside::findWay(request({1005.0f, 1005.0f}, {1005.0f, 1009.0f}), gateAhead);
	EXPECT_TRUE(GuardStepAside::mayEnter(gate));
	ASSERT_FALSE(way.empty());
	EXPECT_EQ(gateAhead(way.back().x, way.back().y), Ground::Open);
	const auto onlyGate = [gate](int x, int y) { return x == 100 && y == 100 ? Ground::Open : gate; };
	EXPECT_TRUE(GuardStepAside::findWay(request({1005.0f, 1005.0f}, {1005.0f, 1009.0f}), onlyGate).empty());
}

TEST(GuardStepAsideTest, CrossesOrdinaryBuildingsButNoWallOrClosedGate)
{
	EXPECT_EQ(GuardStepAside::groundOf({.obstacle = true}), Ground::Building);
	EXPECT_EQ(GuardStepAside::groundOf({.obstacle = true, .wallOrGate = true}), Ground::Barrier);
}

TEST(GuardStepAsideTest, DoesNotCrossForbiddenGroundUnderABuilding)
{
	EXPECT_EQ(GuardStepAside::groundOf({.obstacle = true, .forbidden = true}), Ground::Barrier);
}

TEST(GuardStepAsideTest, TreatsTheGroundBesideAWallAsNarrow)
{
	const auto wall = [](Ground kind)
	{
		return [kind](int x, int) { return x == 101 ? kind : Ground::Open; };
	};
	EXPECT_TRUE(GuardStepAside::isNarrow({100, 100}, wall(Ground::Barrier)));
	EXPECT_TRUE(GuardStepAside::isNarrow({100, 100}, wall(Ground::Building)));
	EXPECT_FALSE(GuardStepAside::isNarrow({99, 100}, wall(Ground::Barrier)));
}

TEST(GuardStepAsideTest, WalksAConnectedWay)
{
	const Request asked = request({2775.0979f, 3096.8015f}, {2775.0f, 3100.0f});
	GuardStepAside::Cell last = GuardStepAside::cellAt(asked.guard);
	for (const auto& cell : GuardStepAside::findWay(asked, groundWith(PAVILLION_AT_2775_3100)))
	{
		EXPECT_LE(std::abs(cell.x - last.x), 1);
		EXPECT_LE(std::abs(cell.y - last.y), 1);
		last = cell;
	}
}

TEST(GuardStepAsideTest, FindsNoWayWhenTheGroundAroundIsClosed)
{
	const auto closed = [](int, int) { return Ground::Closed; };
	EXPECT_TRUE(GuardStepAside::findWay(request({100.0f, 100.0f}, {100.0f, 104.0f}), closed).empty());
}
