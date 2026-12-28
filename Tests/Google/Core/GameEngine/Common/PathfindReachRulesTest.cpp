#include <gtest/gtest.h>
#include <set>

#include "GameLogic/PathfindReachRules.h"
#include "GameLogic/GoalReservationRules.h"

namespace
{
using namespace PathfindReachRules;

TEST(PathfindReachRulesTest, PathDiameterOnlyOverridesPositiveValues)
{
	const auto side = [](float radius, float diameter, int cap = 2) {
		const auto shape = footprint(radius, diameter, 10.0f, cap);
		return 2 * shape.radius + int(shape.centered);
	};
	EXPECT_EQ(3, side(17.6f, 0));
	EXPECT_EQ(3, side(17.6f, -1));
	EXPECT_EQ(2, side(8, 0));
	EXPECT_EQ(2, side(8, 25));
	EXPECT_EQ(2, side(17.6f, 25));
	EXPECT_EQ(4, side(8, 40));
	EXPECT_EQ(5, side(8, 80));
	EXPECT_EQ(3, side(8, 40, 1));
	EXPECT_EQ(1, side(5, 0));
	EXPECT_EQ(2, side(5.1f, 0));
	EXPECT_EQ(1, side(0, 0));
}

TEST(PathfindReachRulesTest, OnlyHordesRestOnCornersThroughEightCells)
{
	const auto side = [](int cells, bool horde) {
		const auto shape = movementFootprint(8, cells * 10.f, 10.f, horde);
		return 2 * shape.radius + int(shape.centered);
	};
	for (int cells = 2; cells <= 5; ++cells)
	{
		EXPECT_EQ(cells, side(cells, true));
		EXPECT_EQ(cells, side(cells, false));
	}
	EXPECT_EQ(4, side(8, true));
	EXPECT_EQ(4, side(6, true));
	EXPECT_EQ(5, side(7, true));
	EXPECT_EQ(5, side(10, true));
	EXPECT_EQ(5, side(6, false));
	EXPECT_EQ(5, side(8, false));
}

TEST(PathfindReachRulesTest, GreatGoblinLeavesRoomForFollowingDestinations)
{
	const auto path = footprint(17.6f, 25, 10.f, 2);
	const auto victim = footprint(17.6f, 0, 10.f, 2);
	EXPECT_EQ(1, path.radius);
	EXPECT_FALSE(path.centered);
	EXPECT_EQ(1, victim.radius);
	EXPECT_TRUE(victim.centered);
	const auto snap = [](int cell, bool centered) {
		return (cell + (centered ? 0.5f : 0.05f)) * 10.f;
	};
	EXPECT_FLOAT_EQ(1400.5f, snap(140, path.centered));
	EXPECT_FLOAT_EQ(3650.5f, snap(365, path.centered));
	EXPECT_FLOAT_EQ(1405.f, snap(140, victim.centered));
	EXPECT_FLOAT_EQ(3655.f, snap(365, victim.centered));
	const auto overlap = [](auto shape, float x, float y, bool centered) {
		const int cx = static_cast<int>(x / 10.f + (centered ? 0.f : 0.5f));
		const int cy = static_cast<int>(y / 10.f + (centered ? 0.f : 0.5f));
		int count = 0;
		for (int j = -shape.radius; j < shape.radius + shape.centered; ++j)
			for (int i = -shape.radius; i < shape.radius + shape.centered; ++i)
				if (140 + i >= cx - 1 && 140 + i < cx + 1 + centered &&
					365 + j >= cy - 1 && 365 + j < cy + 1 + centered)
					++count;
		return count;
	};
	EXPECT_EQ(3, overlap(victim, 1425.f, 3655.f, true));
	EXPECT_EQ(2, overlap(victim, 1420.5f, 3650.5f, false));
	EXPECT_EQ(1, overlap(victim, 1385.f, 3675.f, true));
	EXPECT_EQ(0, overlap(path, 1425.f, 3655.f, true));
	EXPECT_EQ(0, overlap(path, 1420.5f, 3650.5f, false));
	EXPECT_EQ(0, overlap(path, 1385.f, 3675.f, true));
}

using ClaimCells = std::set<std::pair<int, int>>;

void reserveMember(ClaimCells& cells, ClaimPoint destination, ClaimPoint anchor, ClaimPoint position,
	Footprint shape = {1, false})
{
	const auto point = memberClaim(destination, anchor, position);
	reserveClaim(point, shape, {shape.centered}, 10.0f, [&](int x, int y) { cells.emplace(x, y); });
}

TEST(PathfindReachRulesTest, EarlierGrantCarriesEachMemberInWorldAxes)
{
	const ClaimPoint anchor{100, 200};
	const ClaimPoint grant{500, 300};
	const auto claims = [&](bool reverse) {
		ClaimCells cells;
		const ClaimPoint first{124.99f, 185};
		const ClaimPoint second{125.01f, 215};
		reserveMember(cells, grant, anchor, reverse ? second : first);
		reserveMember(cells, grant, anchor, reverse ? first : second);
		return cells;
	};
	const auto cells = claims(false);
	EXPECT_EQ(cells, claims(true));
	EXPECT_EQ(8u, cells.size());
	EXPECT_TRUE(cells.contains({51, 28}));
	EXPECT_FALSE(cells.contains({53, 28}));
	EXPECT_TRUE(cells.contains({53, 32}));
	EXPECT_FALSE(cells.contains({51, 32}));
	EXPECT_FALSE(cells.contains({50, 30}));
}

TEST(PathfindReachRulesTest, SameTickClaimsDoNotDependOnOwnerIteration)
{
	const auto collect = [](bool reverse) {
		ClaimCells cells;
		const auto first = [&]() {
			reserveMember(cells, {1005, 1005}, {205, 405}, {215, 380});
			reserveMember(cells, {1005, 1005}, {205, 405}, {204.99f, 405});
		};
		const auto second = [&]() {
			reserveClaim({1025, 1005}, footprint(17.6f, 0, 10, 2), {footprint(17.6f, 0, 10, 2).centered}, 10,
				[&](int x, int y) { cells.emplace(x, y); });
		};
		if (reverse)
			second();
		first();
		if (!reverse)
			second();
		return cells;
	};
	const auto claims = collect(false);
	EXPECT_EQ(claims, collect(true));
	EXPECT_TRUE(claims.contains({102, 98}));
	EXPECT_TRUE(claims.contains({99, 101}));
	EXPECT_TRUE(claims.contains({103, 101}));
	EXPECT_FALSE(claims.contains({100, 99}));
}

TEST(PathfindReachRulesTest, AWideMonsterClaimsItsRealWidth)
{
	const auto span = [](float radius) {
		const Footprint shape = monsterClaimFootprint(radius, 0, 10);
		return std::pair{-shape.radius, shape.centered ? shape.radius : shape.radius - 1};
	};
	EXPECT_EQ(span(30), (std::pair{-3, 2}));
	EXPECT_EQ(span(40), (std::pair{-4, 3}));
	EXPECT_EQ(span(17.6f), (std::pair{-1, 1}));
	EXPECT_EQ(span(25), (std::pair{-2, 2}));
}

TEST(PathfindReachRulesTest, AWideMonsterRestsFiveCellsBesideATrollThatWasAskedFirst)
{
	const auto firstFree = [](float owner, float walker) {
		ClaimCells taken;
		const Footprint own = monsterClaimFootprint(owner, 0, 10);
		reserveClaim({0, 0}, own, {false}, 10.0f, [&](int x, int y) { taken.emplace(x, y); });
		const Footprint wide = monsterClaimFootprint(walker, 0, 10);
		for (int n = 1; n < 20; ++n)
		{
			bool free = true;
			reserveClaim({n * 10.0f, 0}, wide, {false}, 10.0f, [&](int x, int y) { free = free && !taken.contains({x, y}); });
			if (free)
				return n;
		}
		return 20;
	};
	EXPECT_EQ(5, firstFree(17.6f, 30));
	EXPECT_EQ(5, firstFree(40, 17.6f));
}

TEST(PathfindReachRulesTest, NewQueryReplacesOldGrantAndDropsLostMembers)
{
	const ClaimPoint anchor{400, 400};
	const auto query = [&](ClaimPoint destination, int live) {
		ClaimCells cells;
		if (live > 0)
			reserveMember(cells, destination, anchor, {415, 400}, footprint(8, 0, 10, 2));
		if (live > 1)
			reserveMember(cells, destination, anchor, {370, 400}, footprint(8, 40, 10, 2));
		return cells;
	};
	const auto first = query({600, 500}, 2);
	EXPECT_EQ(20u, first.size());
	EXPECT_TRUE(first.contains({55, 48}));
	EXPECT_FALSE(query({600, 500}, 1).contains({55, 48}));
	EXPECT_FALSE(query({800, 700}, 2).contains({62, 50}));
	EXPECT_TRUE(query({800, 700}, 2).contains({82, 70}));
	EXPECT_TRUE(query(anchor, 1).contains({42, 40}));
	EXPECT_TRUE(query(anchor, 0).empty());
	EXPECT_FALSE(blocksClaim(true, false));
	EXPECT_TRUE(blocksClaim(true, true));
	EXPECT_TRUE(blocksClaim(false, false));
}

TEST(PathfindReachRulesTest, RestingRanksLeaveTheMeasuredApproachCellsFree)
{
	const int highestRow = playerClaimSpan(50, 10).high;
	EXPECT_EQ(4, highestRow);
	const ClaimPoint anchor{485, 505};
	const auto firstFree = [&](ClaimPoint edge, bool fromEast) {
		ClaimCells cells{{48, 50}};
		reserveMember(cells, anchor, anchor, edge);
		for (int n = 0; n < 15; ++n)
		{
			const int x = 50 - (fromEast ? n : 0);
			const int y = 50 - (fromEast ? 0 : n);
			bool occupied = false;
			for (auto [i, j] : cells)
				occupied |= i >= x - 4 && i < x + 4 && j >= y - 5 && j <= y + highestRow;
			if (!occupied)
				return n;
		}
		return 15;
	};
	EXPECT_EQ(8, firstFree({490, 476}, false));
	EXPECT_EQ(9, firstFree({490, 466}, false));
	EXPECT_EQ(10, firstFree({450, 500}, true));
}

TEST(PathfindReachRulesTest, AcceptsOnlyNonObstaclePerimeterCells)
{
	EXPECT_FALSE(shouldAcceptPerimeterCell(true));
	EXPECT_TRUE(shouldAcceptPerimeterCell(false));
}

TEST(PathfindReachRulesTest, ProbesEightDirectionsIncludingDiagonals)
{
	const auto offsets = perimeterProbeOffsets(8);
	ASSERT_EQ(offsets.size(), 8u);
	EXPECT_EQ(offsets[0].dx, 8);
	EXPECT_EQ(offsets[0].dy, 0);
	EXPECT_EQ(offsets[4].dx, 8);
	EXPECT_EQ(offsets[4].dy, 8);
	EXPECT_EQ(offsets[7].dx, -8);
	EXPECT_EQ(offsets[7].dy, -8);

	int cardinalCount = 0;
	int diagonalCount = 0;
	for (const ProbeOffset& o : offsets)
	{
		if ((o.dx == 0) != (o.dy == 0))
			++cardinalCount;
		else if (o.dx != 0 && o.dy != 0)
			++diagonalCount;
	}
	EXPECT_EQ(cardinalCount, 4);
	EXPECT_EQ(diagonalCount, 4);
}

TEST(PathfindReachRulesTest, GiantBirdDestinationFootprintUsesCapFour)
{
	const auto bat = flightDestinationFootprint(12.0f, 0.0f, 10.0f);
	EXPECT_EQ(bat.radius, 1);
	EXPECT_FALSE(bat.centered);
	const auto arcah = flightDestinationFootprint(30.0f, 0.0f, 10.0f);
	EXPECT_EQ(arcah.radius, 3);
	EXPECT_FALSE(arcah.centered);
	const auto smaug = flightDestinationFootprint(59.0f, 0.0f, 10.0f);
	EXPECT_EQ(smaug.radius, 4);
	EXPECT_TRUE(smaug.centered);
}

TEST(PathfindReachRulesTest, ArrivalKeepsAdjacentBirdClaimsDisjoint)
{
	const auto bird = flightDestinationFootprint(30, 0, 10);
	const GoalShape claim{bird.radius, bird.centered, true, 0, false};
	std::set<std::pair<int, int>> neighbour;
	claim.visit(142, 365, [&](int x, int y) { neighbour.emplace(x, y); });
	const int arrivalX = static_cast<int>(claim.coordinate(136, 10) / 10 + 0.5f);
	const int arrivalY = static_cast<int>(claim.coordinate(365, 10) / 10 + 0.5f);
	claim.visit(arrivalX, arrivalY, [&](int x, int y) { neighbour.erase({x, y}); });
	EXPECT_EQ(36u, neighbour.size());
	EXPECT_EQ(136, arrivalX);
	EXPECT_EQ(365, arrivalY);
}

TEST(PathfindReachRulesTest, ReleaseUsesSavedClaimAfterLocomotorChange)
{
	for (const GoalShape original : {GoalShape{3, false, true, 0, false}, GoalShape{4, true, true, 0, false}, GoalShape{2, true, false, 2, true}, GoalShape{2, true, false, 0, true, true}})
	{
		std::set<std::pair<int, int>> cells;
		original.visit(100, 100, [&](int x, int y) { cells.emplace(x, y); });
		GoalShape active{2, true, false, 0, true};
		EXPECT_FALSE(active == original);
		auto saved = original;
		std::array<int, 6> values{};
		int n = 0;
		saved.transfer([&](auto& field) { values.at(n++) = field; });
		n = 0;
		active.transfer([&](auto& field) { field = values.at(n++); });
		EXPECT_TRUE(active == original);
		active.visit(100, 100, [&](int x, int y) { cells.erase({x, y}); });
		EXPECT_TRUE(cells.empty());
	}
}

TEST(PathfindReachRulesTest, EqualGroundGoalSurvivesBridgeEndTransitions)
{
	const GoalShape deck{1, false, false, 2, false};
	const GoalShape end{1, false, false, 2, true};
	const GoalShape air{3, false, true, 0, false};
	const GoalShape ground{1, false, false, 0, true};
	EXPECT_TRUE(GoalReservationRules::keepGroundGoal(deck, end));
	EXPECT_TRUE(GoalReservationRules::keepGroundGoal(end, deck));
	EXPECT_FALSE(GoalReservationRules::keepGroundGoal(air, ground));
	EXPECT_FALSE(GoalReservationRules::keepGroundGoal(deck, ground));
}

TEST(PathfindReachRulesTest, TemporaryMoveCannotInheritFlightReservation)
{
	EXPECT_TRUE(GoalReservationRules::plainFlight(true, false));
	EXPECT_FALSE(GoalReservationRules::plainFlight(true, true));
	EXPECT_FALSE(GoalReservationRules::plainFlight(false, false));
}

TEST(PathfindReachRulesTest, AttackFlightReleasesOnlyOnDeparture)
{
	EXPECT_FALSE(GoalReservationRules::leavesFlightGoal(true, false));
	EXPECT_FALSE(GoalReservationRules::leavesFlightGoal(false, true));
	EXPECT_TRUE(GoalReservationRules::leavesFlightGoal(true, true));
}

TEST(PathfindReachRulesTest, GuardKeepsExactSingleBirdDestination)
{
	EXPECT_TRUE(keepExactDestination(true, true, false, false));
	EXPECT_FALSE(keepExactDestination(true, true, false, true));
}
}

TEST(PathfindReachRulesTest, AClimbRestsOnTheNearestCellInsideTheMap)
{
	const GoalShape corner{3, false};
	const GoalShape middle{2, true};
	const auto rest = [](float at, const GoalShape& shape) { return restInside(at, shape, 10.0f, 0.0f, 4000.0f); };
	EXPECT_FLOAT_EQ(rest(1996.0f, corner), 2000.5f);
	EXPECT_FLOAT_EQ(rest(1994.0f, corner), 1990.5f);
	EXPECT_FLOAT_EQ(rest(1996.0f, middle), 1995.0f);
	EXPECT_FLOAT_EQ(rest(3998.0f, corner), 3990.5f);
	EXPECT_FLOAT_EQ(rest(4000.0f, middle), 3995.0f);
	EXPECT_FLOAT_EQ(rest(2.0f, corner), 0.5f);
	EXPECT_FLOAT_EQ(rest(0.0f, middle), 5.0f);
	EXPECT_FLOAT_EQ(rest(-60.0f, corner), 0.5f);
}

TEST(PathfindReachRulesTest, AClimbNeverRestsOnTheEdgeItself)
{
	const GoalShape corner{3, false};
	const GoalShape middle{2, true};
	EXPECT_FLOAT_EQ(restInside(3994.0f, middle, 10.0f, 0.0f, 3995.0f), 3985.0f);
	EXPECT_FLOAT_EQ(restInside(3999.0f, corner, 10.0f, 0.0f, 3990.5f), 3980.5f);
	EXPECT_FLOAT_EQ(restInside(2.0f, middle, 10.0f, 5.0f, 4000.0f), 15.0f);
	EXPECT_FLOAT_EQ(restInside(0.0f, corner, 10.0f, 0.5f, 4000.0f), 10.5f);
}

TEST(PathfindReachRulesTest, AClimbNeverStepsOntoTheEdgeOrFurtherOffTheMap)
{
	const auto step = [](float next, float current) { return stepInside(next, current, 0.0f, 4000.0f); };
	const auto inside = [](float at) { return 0.0f < at && at < 4000.0f; };
	for (const float next : {-3.0f, 0.0f})
	{
		EXPECT_TRUE(inside(step(next, 2.0f))) << next;
		EXPECT_NEAR(step(next, 2.0f), 0.0f, 0.001f);
	}
	for (const float next : {4000.0f, 4006.0f})
	{
		EXPECT_TRUE(inside(step(next, 3998.0f))) << next;
		EXPECT_NEAR(step(next, 3998.0f), 4000.0f, 0.001f);
	}
	EXPECT_EQ(step(120.0f, 100.0f), 120.0f);
	EXPECT_EQ(step(-40.0f, -50.0f), -40.0f);
	EXPECT_EQ(step(-60.0f, -50.0f), -50.0f);
	EXPECT_EQ(step(-3.0f, 0.0f), 0.0f);
	EXPECT_EQ(step(3.0f, 0.0f), 3.0f);
}

namespace
{
struct BoxAtRest
{
	Footprint shape;
	RestAlignment rest;
};

BoxAtRest boxAtRest(float major, float minor, float pathDiameter = 0.0f)
{
	const auto shape = movementFootprint(std::hypot(major, minor), pathDiameter, 10.0f, false);
	return {shape, restAlignment(shape, pathDiameter, 10.0f, std::min(major, minor))};
}

bool claims(const BoxAtRest& box, float position, int column)
{
	const int cell = box.rest.cell(position, 10.0f);
	bool found = false;
	GoalShape{box.shape.radius, box.shape.centered}.visit(cell, cell, [&](int x, int) { found = found || x == column; });
	return found;
}
}

TEST(PathfindReachRulesTest, ABoxRestsInACentreOnlyIfItsCircleAndItsSmallerSideDo)
{
	EXPECT_FALSE(boxAtRest(30, 8).rest.centered);
	EXPECT_TRUE(boxAtRest(30, 8, 50).rest.centered);
	EXPECT_TRUE(boxAtRest(40, 15).rest.centered);
	EXPECT_TRUE(boxAtRest(30, 17).rest.centered);
	EXPECT_TRUE(boxAtRest(29, 15).rest.centered);
	EXPECT_FALSE(boxAtRest(16, 16).rest.centered);
	EXPECT_FALSE(boxAtRest(20, 6).rest.centered);
}

TEST(PathfindReachRulesTest, ABoxKeepsTheClearanceOfItsWholeCircle)
{
	EXPECT_TRUE(boxAtRest(30, 8).shape.centered);
	EXPECT_FALSE(boxAtRest(16, 16).shape.centered);
	for (const auto& box : {boxAtRest(30, 8), boxAtRest(40, 15), boxAtRest(16, 16), boxAtRest(30, 8, 50)})
		EXPECT_EQ(box.shape.radius, 2);
}

TEST(PathfindReachRulesTest, AnObstacleOnTheOuterRowCountsAsBeforeAtTheRestingPlace)
{
	const auto drake = boxAtRest(30, 8);
	EXPECT_FLOAT_EQ(drake.rest.coordinate(160, 10.0f), 1600.5f);
	for (const int column : {158, 162})
		EXPECT_TRUE(claims(drake, 1600.5f, column));
	for (const int column : {157, 163})
		EXPECT_FALSE(claims(drake, 1600.5f, column));

	const auto trebuchet = boxAtRest(16, 16);
	EXPECT_FLOAT_EQ(trebuchet.rest.coordinate(160, 10.0f), 1600.5f);
	for (const int column : {158, 161})
		EXPECT_TRUE(claims(trebuchet, 1600.5f, column));
	for (const int column : {157, 162})
		EXPECT_FALSE(claims(trebuchet, 1600.5f, column));
}

TEST(PathfindReachRulesTest, GoalClaimAndOccupancyCoverTheSameCellsBeforeAndAfterArrival)
{
	struct Case
	{
		const char* name;
		BoxAtRest unit;
		int first;
		int last;
	};
	const auto horde = movementFootprint(45.0f, 0.0f, 10.0f, true);
	const Case cases[] = {
		{"drake", boxAtRest(30, 8), 158, 162},
		{"trebuchet", boxAtRest(16, 16), 158, 161},
		{"ballista", boxAtRest(40, 15), 157, 161},
		{"horde", {horde, restAlignment(horde, 0.0f, 10.0f, 0.0f)}, 157, 161},
	};
	for (const Case& unit : cases)
	{
		const auto& [shape, rest] = unit.unit;
		const auto columns = [](const auto& visit) {
			std::set<int> found;
			visit([&](int x, int) { found.insert(x); });
			return std::pair{*found.begin(), *found.rbegin()};
		};
		const auto goalAt = [&](const GoalShape& goal, float position) {
			const int cell = rest.cell(position, 10.0f);
			return columns([&](auto mark) { goal.visit(cell, cell, mark); });
		};
		const auto claimAt = [&](float position) {
			return columns([&](auto mark) { reserveClaim({position, position}, shape, rest, 10.0f, mark); });
		};
		const std::pair expected{unit.first, unit.last};
		const float ordered = 1597.0f;
		const GoalShape goal = GoalShape::onGround(shape, rest, 1, true);
		const float arrived = goal.coordinate(rest.cell(ordered, 10.0f), 10.0f);
		EXPECT_EQ(goalAt(goal, ordered), expected) << unit.name;
		EXPECT_EQ(claimAt(ordered), expected) << unit.name;
		EXPECT_FLOAT_EQ(arrived, rest.coordinate(rest.cell(ordered, 10.0f), 10.0f)) << unit.name;
		EXPECT_EQ(goalAt(goal, arrived), expected) << unit.name;
		EXPECT_EQ(claimAt(arrived), expected) << unit.name;
	}
}

TEST(PathfindReachRulesTest, APlayersHordeKeepsTheMeasuredCellsFreeAroundItsGoal)
{
	using namespace PathfindReachRules;
	const auto span = [](float radius) {
		const CellSpan cells = playerClaimSpan(radius, 10.0f);
		return std::pair{cells.low, cells.high};
	};
	EXPECT_EQ(span(30.0f), (std::pair{-3, 2}));
	EXPECT_EQ(span(45.0f), (std::pair{-4, 4}));
	EXPECT_EQ(span(24.0f), (std::pair{-2, 2}));
}

TEST(PathfindReachRulesTest, AScriptedRectangleHordeTakesTheSameCellsAsAPlayersHorde)
{
	using namespace PathfindReachRules;
	const auto span = [](float radius) {
		const CellSpan cells = scriptClaimSpan({true}, radius, 10.0f);
		return std::pair{cells.low, cells.high};
	};
	EXPECT_EQ(span(30.4f), (std::pair{-3, 2}));
	EXPECT_EQ(span(12.0f), (std::pair{-1, 0}));
	EXPECT_EQ(span(30.0f), (std::pair{-3, 2}));
	EXPECT_EQ(span(40.0f), (std::pair{-4, 3}));
	EXPECT_EQ(span(45.0f), (std::pair{-4, 4}));
	EXPECT_EQ(span(50.0f), (std::pair{-5, 4}));
}

TEST(PathfindReachRulesTest, AScriptedRoundHordeTakesItsRoundFootprintAndNoRowMore)
{
	using namespace PathfindReachRules;
	const auto span = [](float circle, float diameter) {
		const CellSpan cells = scriptClaimSpan({false, circle, diameter}, 0.0f, 10.0f);
		return std::pair{cells.low, cells.high};
	};
	EXPECT_EQ(span(20.0f, 0.0f), (std::pair{-2, 1}));
	EXPECT_EQ(span(24.0f, 0.0f), (std::pair{-2, 2}));
	EXPECT_EQ(span(24.0f, 40.0f), (std::pair{-2, 1}));
	EXPECT_EQ(span(70.0f, 0.0f), (std::pair{-4, 4}));
}

TEST(PathfindReachRulesTest, AMovingHordeClaimsItsSeatsOnTheNearestTwelfthOfATurn)
{
	constexpr float DEGREE = 3.14159265f / 180.0f;
	const std::pair<float, float> turns[] = {{0.0f, 0.0f}, {14.0f, 0.0f}, {16.0f, 30.0f}, {-14.0f, 0.0f}, {-91.0f, -90.0f},
		{-31.0f, -30.0f}, {-29.9f, 0.0f}, {-16.0f, 0.0f}, {44.0f, 30.0f}, {46.0f, 60.0f}, {74.0f, 60.0f}, {76.0f, 90.0f},
		{104.0f, 90.0f}, {106.0f, 120.0f}, {164.0f, 150.0f}, {166.0f, 180.0f}, {-164.0f, -150.0f}, {-46.0f, -60.0f}};
	for (const auto& [march, seats] : turns)
		EXPECT_NEAR(PathfindReachRules::claimBearing({300.0f * std::cos(march * DEGREE), 300.0f * std::sin(march * DEGREE)}),
			seats * DEGREE, 1e-5f) << march;
}

TEST(PathfindReachRulesTest, AMarchOnAnExactDiagonalClaimsTheNextTwelfth)
{
	constexpr float DEGREE = 3.14159265f / 180.0f;
	EXPECT_NEAR(PathfindReachRules::claimBearing({500.0f, 500.0f}), 60.0f * DEGREE, 1e-5f);
	EXPECT_NEAR(PathfindReachRules::claimBearing({-500.0f, 500.0f}), 150.0f * DEGREE, 1e-5f);
	EXPECT_NEAR(PathfindReachRules::claimBearing({-500.0f, -500.0f}), -120.0f * DEGREE, 1e-5f);
	EXPECT_NEAR(PathfindReachRules::claimBearing({500.0f, -500.0f}), -30.0f * DEGREE, 1e-5f);
}

TEST(PathfindReachRulesTest, AMoveWithoutLengthKeepsTheFacingOfTheHorde)
{
	using PathfindReachRules::marchBearing;
	EXPECT_FLOAT_EQ(marchBearing({0.0f, 0.0f}, 1.2f), 1.2f);
	EXPECT_FLOAT_EQ(marchBearing({50.0f, 0.0f}, 1.2f), 0.0f);
}

TEST(PathfindReachRulesTest, OnlySteppingOutOfTheWayKeepsThePlacesOfASeparateMove)
{
	using PathfindReachRules::keepsSeparatePlaces;
	EXPECT_TRUE(keepsSeparatePlaces(true, true));
	EXPECT_FALSE(keepsSeparatePlaces(true, false));
	EXPECT_FALSE(keepsSeparatePlaces(false, true));
}

TEST(PathfindReachRulesTest, SkipsOnlyHordesWhoseSeatsCannotTouchTheWindow)
{
	using namespace PathfindReachRules;
	constexpr float CELL = 10.0f;
	constexpr float REACH = 60.0f;
	const ClaimWindow window{100, 100, 20, 10};
	EXPECT_FALSE(seatsCanReach({2000.0f, 1050.0f}, REACH, window, CELL));
	EXPECT_FALSE(seatsCanReach({1100.0f, 100.0f}, REACH, window, CELL));
	for (float x = 700.0f; x < 1500.0f; x += 7.0f)
		for (float y = 700.0f; y < 1400.0f; y += 7.0f)
			for (const ClaimPoint seat : {ClaimPoint{REACH, 0.0f}, {-REACH, 0.0f}, {0.0f, REACH}, {0.0f, -REACH}})
			{
				bool touches = false;
				reserveClaim({x + seat.x, y + seat.y}, {2, true}, {false}, CELL, [&](int cellX, int cellY) {
					touches = touches || (cellX >= window.left && cellX < window.left + window.width &&
						cellY >= window.bottom && cellY < window.bottom + window.height);
				});
				EXPECT_TRUE(!touches || seatsCanReach({x, y}, REACH, window, CELL));
			}
}
