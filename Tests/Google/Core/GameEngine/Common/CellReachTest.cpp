#include <cmath>
#include <gtest/gtest.h>

#include "GameLogic/CellReach.h"

using CellReach::Footprint;

namespace
{
float testCeil(float v) { return std::ceil(v); }
}

TEST(CellReachTest, StandingCellReachUsesCeiling)
{
	EXPECT_EQ(CellReach::standingCellReach(0.0f, 10.0f, &testCeil), 0);
	EXPECT_EQ(CellReach::standingCellReach(9.0f, 10.0f, &testCeil), 1);
	EXPECT_EQ(CellReach::standingCellReach(10.0f, 10.0f, &testCeil), 1);
	EXPECT_EQ(CellReach::standingCellReach(11.5f, 10.0f, &testCeil), 2);
	EXPECT_EQ(CellReach::standingCellReach(20.0f, 10.0f, &testCeil), 2);
	EXPECT_EQ(CellReach::standingCellReach(25.0f, 10.0f, &testCeil), 3);
	EXPECT_EQ(CellReach::standingCellReach(35.0f, 10.0f, &testCeil), 4);
	EXPECT_EQ(CellReach::standingCellReach(36.0f, 10.0f, &testCeil), 4);
}

TEST(CellReachTest, StructureCellBoundsMatchSymmetricTowerReach)
{
	const int reach = CellReach::standingCellReach(11.5f, 10.0f, &testCeil);
	EXPECT_TRUE((Footprint{17, 110, 1, false}).withinCellBounds(20, 24, 108, 112, reach));
	EXPECT_FALSE((Footprint{16, 110, 1, false}).withinCellBounds(20, 24, 108, 112, reach));
	EXPECT_TRUE((Footprint{28, 110, 1, false}).withinCellBounds(20, 24, 108, 112, reach));
	EXPECT_FALSE((Footprint{29, 110, 1, false}).withinCellBounds(20, 24, 108, 112, reach));
}

TEST(CellReachTest, ThreeCellAttackerAgainstTwoCellTarget)
{
	const Footprint original{150, 310, 1, false};
	const Footprint shifted{151, 310, 1, false};
	const Footprint before{154, 310, 1, true};
	const Footprint after{155, 310, 1, true};
	EXPECT_TRUE(before.within(original, 2));
	EXPECT_FALSE(after.within(original, 2));
	EXPECT_TRUE(after.within(shifted, 2));
	EXPECT_FALSE(before.within(original, 1));
	EXPECT_TRUE(original.within(before, 2));
	EXPECT_FALSE(original.within(after, 2));
}

TEST(CellReachTest, RearOpeningAndContactNodeUseDifferentReach)
{
	const Footprint victim{210, 190, 1, false};
	const Footprint direct{213, 190, 1, true};
	const Footprint continuing{214, 190, 1, true};
	const Footprint contact{212, 190, 1, true};
	EXPECT_TRUE(direct.within(victim, 1));
	EXPECT_FALSE(continuing.within(victim, 1));
	EXPECT_TRUE(continuing.within({211, 190, 1, false}, 1));
	EXPECT_FALSE(direct.within(victim, 0));
	EXPECT_TRUE(contact.within(victim, 0));
}

TEST(CellReachTest, BothAxesMustClearOnEitherSide)
{
	const Footprint target{150, 310, 1, false};
	EXPECT_TRUE(target.within({154, 314, 1, true}, 2));
	EXPECT_FALSE(target.within({154, 315, 1, true}, 2));
	EXPECT_TRUE(target.within({145, 305, 1, true}, 2));
	EXPECT_FALSE(target.within({144, 305, 1, true}, 2));
	EXPECT_FALSE(target.within({145, 304, 1, true}, 2));
}

TEST(CellReachTest, StrictInteriorSeparatesTwoStructureEdges)
{
	const auto barracks = CellReach::interiorCells(231.27f, 38.7f, 10.0f, std::floor, testCeil);
	const auto tower = CellReach::interiorCells(225.0f, 30.0f, 10.0f, std::floor, testCeil);
	EXPECT_EQ(barracks.first, 19);
	EXPECT_EQ(tower.first, 20);
	EXPECT_EQ(tower.last, 24);
	auto reaches = [](Footprint unit, CellReach::CellSpan span, float range)
	{
		return unit.withinCellBounds(span.first, span.last, 107, 113, CellReach::standingCellReach(range, 10.0f, testCeil));
	};
	for (auto span : {barracks, tower})
	{
		EXPECT_EQ(reaches({15, 110, 1, false}, span, 25), span.first == 19);
		EXPECT_EQ(reaches({15, 110, 1, true}, span, 11.5f), span.first == 19);
		EXPECT_FALSE(reaches({15, 110, 1, false}, span, 20));
		EXPECT_FALSE(reaches({15, 110, 2, false}, span, 10));
		EXPECT_EQ(reaches({15, 110, 2, false}, span, 11.5f), span.first == 19);
		EXPECT_EQ(reaches({15, 110, 3, true}, span, 0), span.first == 19);
	}
	EXPECT_TRUE(reaches({18, 110, 1, false}, tower, 11.5f));
}

TEST(CellReachTest, HordeMembersReachOneCellLessOverCoveredCells)
{
	EXPECT_EQ(CellReach::meleeCellReach(9.0f, 10.0f, &testCeil), 0);
	EXPECT_EQ(CellReach::meleeCellReach(11.5f, 10.0f, &testCeil), 1);
	EXPECT_EQ(CellReach::meleeCellReach(25.0f, 10.0f, &testCeil), 2);
	const auto barracks = CellReach::coveredCells(231.27f, 38.7f, 10.0f, std::floor, &testCeil);
	EXPECT_EQ(barracks.first, 19);
	EXPECT_EQ(barracks.last, 26);
	const auto tower = CellReach::coveredCells(225.0f, 30.0f, 10.0f, std::floor, &testCeil);
	EXPECT_EQ(tower.first, 19);
	EXPECT_EQ(tower.last, 25);
}

TEST(CellReachTest, WalkingSinglesGetNoStructureCellReach)
{
	EXPECT_TRUE(CellReach::structureReachApplies(false, 0.0f));
	EXPECT_FALSE(CellReach::structureReachApplies(false, 0.01f));
	EXPECT_TRUE(CellReach::structureReachApplies(true, 4.0f));
}

namespace
{
float testFloor(float value) { return std::floor(value); }
float testSqrt(float value) { return std::sqrt(value); }

CellReach::Footprint singleCellAt(float x, float y)
{
	return {static_cast<int>(std::floor(0.5f + x / 10.0f)), static_cast<int>(std::floor(0.5f + y / 10.0f)), 1, false};
}

bool touches(float ax, float ay, float vx, float vy, float speed)
{
	return CellReach::meleeUnitContact(singleCellAt(ax, ay), singleCellAt(vx, vy), speed, 1);
}
}

TEST(CellReachTest, AWalkingSingleUnitStopsOnTheFirstFrameItsCellsTouch)
{
	EXPECT_FALSE(touches(755.00f, 400.46f, 730.0f, 400.0f, 3.3f));
	EXPECT_TRUE(touches(751.67f, 400.49f, 730.0f, 400.0f, 3.3f));
	EXPECT_FALSE(touches(2354.31f, 753.07f, 2380.0f, 730.0f, 3.7f));
	EXPECT_TRUE(touches(2358.01f, 751.53f, 2380.0f, 730.0f, 3.7f));
	EXPECT_FALSE(touches(1106.03f, 400.03f, 1082.0f, 400.2f, 5.0f));
	EXPECT_TRUE(touches(1101.04f, 400.44f, 1082.0f, 400.2f, 5.0f));
}

TEST(CellReachTest, AStandingSingleUnitReachesOneCellFurther)
{
	EXPECT_TRUE(touches(2083.86f, 433.86f, 2050.0f, 400.0f, 0.0f));
	EXPECT_FALSE(touches(2083.86f, 433.86f, 2050.0f, 400.0f, 1.0f));
	EXPECT_FALSE(touches(1680.5f, 1020.5f, 1716.0f, 1055.0f, 0.0f));
}

TEST(CellReachTest, TheContactGoalIsTheFirstTouchingCellOnTheLineToTheTarget)
{
	const auto goal = [](float fromX, float fromY) {
		const auto victim = singleCellAt(2100.0f, 1300.0f);
		return CellReach::firstContactCell(fromX, fromY, 2100.0f, 1300.0f, 10.0f, &testFloor, &testSqrt,
			[&](int x, int y) { return CellReach::Footprint{x, y, 1, false}.within(victim, 0); });
	};
	EXPECT_TRUE(goal(2175.0f, 1300.0f).found);
	EXPECT_EQ(goal(2175.0f, 1300.0f).x, 2120.5f);
	EXPECT_EQ(goal(2175.0f, 1300.0f).y, 1300.5f);
	EXPECT_EQ(goal(2025.0f, 1300.0f).x, 2080.5f);
	EXPECT_EQ(goal(2156.0f, 1356.0f).x, 2120.5f);
	EXPECT_EQ(goal(2156.0f, 1356.0f).y, 1320.5f);
}

TEST(CellReachTest, TheContactGoalAtABuildingLiesOneCellBeyondTheFirstTouch)
{
	const auto goal = CellReach::firstContactCell(1600.0f, 2000.0f, 1675.0f, 2000.0f, 10.0f, &testFloor, &testSqrt,
		[](int x, int y) { return CellReach::Footprint{x, y, 1, false}.withinCellBounds(164, 171, 196, 203, 0); });
	EXPECT_TRUE(goal.found);
	EXPECT_EQ(goal.x, 1630.5f);
}

TEST(CellReachTest, ABuildingCornerIsMeasuredAcrossBothAxesTogether)
{
	const auto touches = [](int x, int y, int reach) {
		return CellReach::Footprint{x, y, 1, false}.withinCellBounds(308, 311, 272, 274, reach);
	};
	EXPECT_TRUE(touches(306, 272, 1));
	EXPECT_TRUE(touches(306, 271, 1));
	EXPECT_FALSE(touches(306, 270, 1));
	EXPECT_TRUE(touches(307, 270, 1));
	EXPECT_TRUE(touches(306, 270, 2));
	EXPECT_TRUE(touches(307, 271, 0));
	EXPECT_FALSE(touches(306, 271, 0));
}

TEST(CellReachTest, SlowRiderStopsOneCellBeyondTouching)
{
	const Footprint victim{150, 310, 1, false};
	EXPECT_TRUE((CellReach::slowRiderContact(Footprint{153, 310, 1, false}, victim)));
	EXPECT_FALSE((CellReach::slowRiderContact(Footprint{154, 310, 1, false}, victim)));
}

TEST(CellReachTest, AHordeMemberEntersReachByCells)
{
	EXPECT_FALSE((CellReach::memberMeleeContact(Footprint{34, 133, 1, false}, Footprint{30, 130, 1, false}, 11.5f, 10.0f, &testCeil)));
	EXPECT_TRUE((CellReach::memberMeleeContact(Footprint{33, 133, 1, false}, Footprint{30, 130, 1, false}, 11.5f, 10.0f, &testCeil)));
	EXPECT_FALSE((CellReach::memberMeleeContact(Footprint{274, 316, 1, false}, Footprint{270, 310, 1, false}, 35.0f, 10.0f, &testCeil)));
	EXPECT_TRUE((CellReach::memberMeleeContact(Footprint{273, 315, 1, false}, Footprint{270, 310, 1, false}, 35.0f, 10.0f, &testCeil)));
	EXPECT_FALSE((CellReach::memberMeleeContact(Footprint{94, 133, 1, false}, Footprint{90, 130, 1, false}, 11.5f, 10.0f, &testCeil)));
	EXPECT_TRUE((CellReach::memberMeleeContact(Footprint{93, 133, 1, false}, Footprint{90, 130, 1, false}, 11.5f, 10.0f, &testCeil)));
	EXPECT_FALSE((CellReach::memberMeleeContact(Footprint{154, 307, 1, false}, Footprint{150, 310, 1, false}, 20.0f, 10.0f, &testCeil)));
	EXPECT_TRUE((CellReach::memberMeleeContact(Footprint{153, 307, 1, false}, Footprint{150, 310, 1, false}, 20.0f, 10.0f, &testCeil)));
	EXPECT_FALSE((CellReach::memberMeleeContact(Footprint{32, 244, 1, false}, Footprint{30, 250, 1, false}, 35.0f, 10.0f, &testCeil)));
	EXPECT_TRUE((CellReach::memberMeleeContact(Footprint{32, 245, 1, false}, Footprint{30, 250, 1, false}, 35.0f, 10.0f, &testCeil)));
}

TEST(CellReachTest, StationaryMixedMeleeRequiresTouchingFootprints)
{
	const Footprint victim{30, 130, 1, false};
	EXPECT_TRUE((CellReach::memberStationaryMeleeContact(Footprint{32, 132, 1, false}, victim)));
	EXPECT_FALSE((CellReach::memberStationaryMeleeContact(Footprint{33, 130, 1, false}, victim)));
	EXPECT_FALSE((CellReach::memberStationaryMeleeContact(Footprint{30, 133, 1, false}, victim)));
	EXPECT_TRUE((CellReach::memberMeleeContact(Footprint{33, 130, 1, false}, victim, 11.5f, 10.0f, &testCeil)));
	EXPECT_TRUE((CellReach::memberStationaryMeleeContact(Footprint{94, 190, 1, false}, Footprint{99, 190, CellReach::kMemberVictimCap, true})));
	EXPECT_FALSE((CellReach::memberStationaryMeleeContact(Footprint{93, 190, 1, false}, Footprint{99, 190, CellReach::kMemberVictimCap, true})));
}

TEST(CellReachTest, FireDrakeTouchesASoldierFourCellsAway)
{
	const float drake = std::sqrt(30.0f * 30.0f + 8.0f * 8.0f);
	const int radius = CellReach::uncappedFootprintRadius(drake, 10.0f, &testFloor);
	EXPECT_EQ(3, radius);
	EXPECT_EQ(15, CellReach::uncappedFootprintRadius(150.0f, 10.0f, &testFloor));
	const auto goalBefore = [radius](float from, float soldier) {
		const Footprint victim{static_cast<int>(soldier / 10.0f + 0.5f), 250, 1, false};
		return CellReach::firstContactCell(from, 2500.0f, soldier, 2500.0f, 10.0f, &testFloor,
			[](float value) { return std::sqrt(value); },
			[&](int x, int y) { return Footprint{x, y, radius, false}.within(victim, 0); }).x;
	};
	EXPECT_FLOAT_EQ(940.5f, goalBefore(1100.0f, 900.0f));
	EXPECT_FLOAT_EQ(1960.5f, goalBefore(1800.0f, 2000.0f));
	EXPECT_FLOAT_EQ(720.5f, goalBefore(600.0f, 760.0f));
}

TEST(CellReachTest, WideWalkerStrikesOnTheFirstFrameInsideItsContactCell)
{
	const Footprint boromir{90, 250, 1, false};
	EXPECT_FALSE((CellReach::wideContact(Footprint{95, 250, 3, false}, boromir, 13.0f, 2, true)));
	EXPECT_TRUE((CellReach::wideContact(Footprint{94, 250, 3, false}, boromir, 13.0f, 2, true)));
	EXPECT_TRUE((CellReach::wideContact(Footprint{95, 250, 3, false}, boromir, 0.0f, 2, true)));
	EXPECT_FALSE((CellReach::wideContact(Footprint{95, 250, 3, false}, boromir, 0.0f, 2, false)));
}

TEST(CellReachTest, LargeVictimsStillAllowGeometricWeaponReach)
{
	const auto exceeds = [](float boundingRadius) {
		return CellReach::exceedsFootprintCap(boundingRadius, 10.0f, &testFloor, 2);
	};
	EXPECT_FALSE(exceeds(8.0f));
	EXPECT_FALSE(exceeds(17.6f));
	EXPECT_TRUE(exceeds(std::sqrt(48.0f * 48.0f + 24.0f * 24.0f)));
	EXPECT_TRUE(exceeds(150.0f));
}

TEST(CellReachTest, LargeVictimsHaveSeparateMeleeAndMovementCaps)
{
	const auto touches = [](float x, float y, int vx, int vy) {
		const Footprint member{int(testFloor(x / 10 + 0.5f)), int(testFloor(y / 10 + 0.5f)), 1, false};
		return CellReach::memberMeleeContact(member, {vx, vy, CellReach::kMemberVictimCap, true},
			11.5f, 10.0f, &testCeil);
	};
	EXPECT_EQ(CellReach::kUnitFootprintCap, 2);
	EXPECT_FALSE(touches(920.82f, 1900.26f, 99, 190));
	EXPECT_TRUE(touches(930.82f, 1900.26f, 99, 190));
	EXPECT_TRUE(touches(930.82f, 1960.26f, 99, 190));
	EXPECT_TRUE(touches(930.82f, 1840.26f, 99, 190));
	EXPECT_FALSE(touches(2233, 2405.8f, 230, 240));
	EXPECT_TRUE(touches(2243, 2405.8f, 230, 240));
	EXPECT_FALSE(touches(2287.5f, 2329.2f, 230, 240));
	EXPECT_TRUE(touches(2287.5f, 2339.2f, 230, 240));
	EXPECT_TRUE(touches(2242.4f, 1067.7f, 230, 100));
}

TEST(CellReachTest, StructureReachAllowsOneCellDiagonalAtReachTwoAndThree)
{
	const auto reaches = [](int excessX, int excessY, int reach) {
		return Footprint{19 - excessX, 107 - excessY, 1, false}.withinCellBounds(20, 24, 108, 112, reach);
	};
	EXPECT_FALSE(reaches(1, 1, 1));
	EXPECT_TRUE(reaches(2, 1, 2));
	EXPECT_TRUE(reaches(1, 2, 2));
	EXPECT_FALSE(reaches(2, 2, 2));
	EXPECT_FALSE(reaches(3, 0, 2));
	EXPECT_FALSE(reaches(3, 1, 2));
	EXPECT_TRUE(reaches(3, 1, 3));
	EXPECT_TRUE(reaches(1, 3, 3));
	EXPECT_FALSE(reaches(4, 0, 3));
	EXPECT_FALSE(reaches(4, 1, 3));
}

TEST(CellReachTest, CoveredCellsExcludesUpperEdgeOnGridLine)
{
	const auto gridAligned = CellReach::coveredCells(220.0f, 30.0f, 10.0f, std::floor, &testCeil);
	EXPECT_EQ(gridAligned.first, 19);
	EXPECT_EQ(gridAligned.last, 24);

	const auto xs = CellReach::coveredCells(225.0f, 30.0f, 10.0f, std::floor, &testCeil);
	const auto ys = CellReach::coveredCells(200.0f, 30.0f, 10.0f, std::floor, &testCeil);
	EXPECT_FALSE(singleCellAt(225.0f - 65.0f, 200.0f + 60.0f).withinCellBounds(xs.first, xs.last, ys.first, ys.last, 2));
	EXPECT_TRUE(singleCellAt(225.0f - 55.0f, 200.0f + 60.0f).withinCellBounds(xs.first, xs.last, ys.first, ys.last, 2));
}

TEST(CellReachTest, UnitsUpToRadiusTwentyFiveStayWithinTheUnitCap)
{
	EXPECT_FALSE(CellReach::exceedsFootprintCap(16.0f, 10.0f, &testFloor, CellReach::kUnitFootprintCap));
	EXPECT_FALSE(CellReach::exceedsFootprintCap(25.0f, 10.0f, &testFloor, CellReach::kUnitFootprintCap));
	EXPECT_TRUE(CellReach::exceedsFootprintCap(150.0f, 10.0f, &testFloor, CellReach::kUnitFootprintCap));
}

TEST(CellReachTest, CornerContactWithStructureCellsIsNotAnEdge)
{
	const auto ramAt = [](int x) { return Footprint{x, 150, 2, false}; };
	EXPECT_TRUE(ramAt(306).withinCellBounds(308, 311, 152, 154, 0));
	EXPECT_FALSE(ramAt(306).sharesEdgeWithCellBounds(308, 311, 152, 154));
	EXPECT_TRUE(ramAt(307).sharesEdgeWithCellBounds(308, 311, 152, 154));
	EXPECT_FALSE(ramAt(306).sharesEdgeWithCellBounds(309, 316, 142, 154));
	EXPECT_TRUE(ramAt(307).sharesEdgeWithCellBounds(309, 316, 142, 154));
	EXPECT_TRUE(ramAt(310).sharesEdgeWithCellBounds(309, 316, 142, 154));
}

TEST(CellReachTest, EdgeContactFollowsTheFootprintOnBothAxes)
{
	const Footprint centered{10, 10, 1, true};
	EXPECT_TRUE(centered.sharesEdgeWithCellBounds(12, 12, 11, 11));
	EXPECT_TRUE(centered.sharesEdgeWithCellBounds(11, 11, 8, 8));
	EXPECT_FALSE(centered.sharesEdgeWithCellBounds(12, 12, 12, 12));
	EXPECT_FALSE(centered.sharesEdgeWithCellBounds(8, 8, 8, 8));
	EXPECT_FALSE(centered.sharesEdgeWithCellBounds(13, 13, 10, 10));
	const Footprint corner{10, 10, 1, false};
	EXPECT_TRUE(corner.sharesEdgeWithCellBounds(8, 8, 9, 9));
	EXPECT_TRUE(corner.sharesEdgeWithCellBounds(11, 11, 10, 10));
	EXPECT_FALSE(corner.sharesEdgeWithCellBounds(11, 11, 11, 11));
	EXPECT_FALSE(corner.sharesEdgeWithCellBounds(12, 12, 10, 10));
}
