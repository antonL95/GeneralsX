#include "GameLogic/BlockRoute.h"
#include "GameLogic/BuildingReachRules.h"
#include "GameLogic/CellRoute.h"
#include "RouteFixtures.h"

#include <cmath>
#include <gtest/gtest.h>

using namespace BuildingReachRules;

namespace
{
struct RecordedGoal
{
	float offset;
	Point2D facing;
	Point2D source;
	Point2D target;
	Point2D goal;
	float major = 40.0f;
	float undersizedMinimum = 97.5f;
	std::vector<RouteFixtures::Box> walls{};
	float targetRadius = 8.0f;
};

float root(float value)
{
	return std::sqrt(value);
}

RouteGrid::Cell cellAt(Point2D point, float shift)
{
	return {static_cast<int>(std::floor((point.x + shift) / 10)), static_cast<int>(std::floor((point.y + shift) / 10))};
}

Point2D firstGoal(const RecordedGoal& lane)
{
	RouteFixtures::Lane ground{};
	ground.solid = lane.walls;
	const RouteFixtures::Map map(ground);
	const PathfindReachRules::Footprint body{2, true};
	const MathOps math{root};
	const SiegeBox box{lane.major, 15.0f, lane.offset};
	const RouteGrid::Cell start = cellAt(lane.source, 5);
	const RouteGrid::Cell entry = cellAt(siegeRouteEntry(lane.source, lane.target, lane.targetRadius, math), 0);
	BlockRoute::Search blocks;
	CellRoute::Search cells;
	const auto accepts = [&](RouteGrid::Cell cell) {
		const float gap = siegeBoxGap(lane.target.x - (cell.x * 10 + 5), lane.target.y - (cell.y * 10 + 5),
			lane.facing.x, lane.facing.y, box, lane.targetRadius, math);
		return cell != start && siegeGoalLeavesPlace(lane.source, {cell.x * 10.0f + 5, cell.y * 10.0f + 5}) && siegeGoalFarEnough(gap, lane.undersizedMinimum) && siegeGoalNearEnough(gap, 0.0f, 497.5f) &&
			!CellRoute::solidUnderBody(map, body, cell);
	};
	const auto& way = cells.findFirst(map, {body, false}, start, cellAt(lane.target, 0),
		blocks.find(map, start, entry, entry, BlockRoute::kFiringCellPopLimit), accepts);
	return way.empty() ? Point2D{} : Point2D{way.back().x * 10.0f + 5, way.back().y * 10.0f + 5};
}
}

TEST(SiegeCell, FirstCellTakenThatFitsIsTheRecordedGoal)
{
	const RecordedGoal lanes[] = {
		{-22.5f, {1, 0}, {2035, 420}, {1960, 420}, {1965, 295}},
		{-22.5f, {0, 1}, {2675, 420}, {2600, 420}, {2715, 325}},
		{-22.5f, {0, 1}, {3170, 255}, {3170, 330}, {3175, 175}},
		{-22.5f, {0, -1}, {3650, 575}, {3650, 650}, {3525, 635}},
		{0.0f, {1, 0}, {2355, 900}, {2280, 900}, {2395, 805}},
		{0.0f, {0, 1}, {2995, 900}, {2920, 900}, {3035, 815}},
		{0.0f, {0, 1}, {1730, 1215}, {1730, 1290}, {1735, 1135}},
		{0.0f, {0, -1}, {3330, 1215}, {3330, 1290}, {3335, 1135}},
		{-10.0f, {1, 0}, {2675, 1380}, {2600, 1380}, {2705, 1265}},
		{-10.0f, {0, 1}, {435, 1540}, {360, 1540}, {475, 1455}},
		{-10.0f, {0, 1}, {1890, 255}, {1890, 330}, {1895, 175}},
		{-10.0f, {0, -1}, {2530, 255}, {2530, 330}, {2405, 315}},
		{22.5f, {1, 0}, {3315, 420}, {3240, 420}, {3355, 325}},
		{22.5f, {0, 1}, {2035, 900}, {1960, 900}, {2085, 905}},
		{22.5f, {0, 1}, {3650, 735}, {3650, 810}, {3525, 795}},
		{22.5f, {0, -1}, {2530, 895}, {2530, 970}, {2535, 815}},
		{-22.5f, {1, 0}, {3155, 1220}, {3080, 1220}, {3085, 1095}},
		{-22.5f, {0, 1}, {1715, 1380}, {1640, 1380}, {1755, 1285}},
		{-22.5f, {0, 1}, {2210, 1375}, {2210, 1450}, {2215, 1295}},
		{-22.5f, {0, -1}, {3650, 1375}, {3650, 1450}, {3525, 1435}},
		{0.0f, {1, 0}, {2775, 3700}, {2700, 3700}, {2565, 3835}, 29.0f, 147.5f},
	};
	for (const RecordedGoal& lane : lanes)
	{
		const Point2D found = firstGoal(lane);
		EXPECT_EQ(found.x, lane.goal.x) << lane.source.x << ',' << lane.source.y << " offset " << lane.offset;
		EXPECT_EQ(found.y, lane.goal.y) << lane.source.x << ',' << lane.source.y << " offset " << lane.offset;
	}
}

TEST(SiegeCell, RetreatFromASolidTowerLeavesThePlaceOfTheEngine)
{
	const RecordedGoal lane{0.0f, {-0.9060f, 0.4232f}, {1065.0328f, 2104.998f}, {1225, 2100}, {}, 29.0f, 97.5f,
		{{120, 208, 124, 211}}, 30.0f};
	const Point2D found = firstGoal(lane);
	ASSERT_NE(found.x, 0.0f);
	EXPECT_TRUE(siegeGoalLeavesPlace(lane.source, found)) << found.x << ',' << found.y;
}

TEST(SiegeCell, AnEngineWithoutAnyFiringCellIsCorneredAndAsksNoSecondTime)
{
	const RecordedGoal lane{0.0f, {-1, 0}, {1605, 1605}, {1605, 1480}, {}, 40.0f, 97.5f,
		{{157, 100, 157, 163}, {163, 100, 163, 163}, {157, 163, 163, 163},{157, 100, 163, 100}, {158, 146, 162, 149}}};
	const Point2D found = firstGoal(lane);
	ASSERT_EQ(found.x, 0.0f);
	EXPECT_FALSE(isSiegeRetreat({}, lane.source));
	const CorneredSiege<int> cornered{7, lane.source};
	EXPECT_TRUE(cornered.holds(7, lane.source));
	EXPECT_FALSE((StandingSiege{.againstOwnTarget = true, .cornered = cornered.holds(7, lane.source)}.isMeasuredByTurnedBox()));
}

TEST(SiegeCell, AWayCutBackToTheEngineIsNoRetreat)
{
	const Point2D standing{1604.0f, 1603.0f};
	EXPECT_FALSE(isSiegeRetreat({true, true, {1605.0f, 1605.0f}}, standing));
	EXPECT_FALSE(isSiegeRetreat({true, false, {1605.0f, 1625.0f}}, standing));
	EXPECT_TRUE(isSiegeRetreat({true, true, {1605.0f, 1625.0f}}, standing));
}

TEST(SiegeCell, AnEngineIsCorneredOnlyAtItsPlaceAndByItsBuilding)
{
	const CorneredSiege<int> cornered{7, {1605.0f, 1605.0f}};
	EXPECT_FALSE(cornered.holds(8, {1605.0f, 1605.0f}));
	EXPECT_FALSE(cornered.holds(7, {1605.0f, 1610.0f}));
	EXPECT_FALSE(CorneredSiege<int>{}.holds(0, {0.0f, 0.0f}));
}

TEST(SiegeCell, RetreatInAClosedLaneNeverEndsWhereTheEngineStands)
{
	const RecordedGoal lane{-22.5f, {1, 0}, {1605, 1605}, {1605, 1480}, {1605, 1355}, 40.0f, 97.5f,
		{{157, 100, 157, 170}, {163, 100, 163, 170}, {158, 163, 162, 163}}};
	const Point2D found = firstGoal(lane);
	EXPECT_EQ(found.x, lane.goal.x);
	EXPECT_EQ(found.y, lane.goal.y);
}
