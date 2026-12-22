#include <gtest/gtest.h>
#include "GameLogic/HordeMelee.h"

TEST(HordeMeleeTest, CountClaimedCellsAcrossTheWholeGoal)
{
	const CellReach::Footprint guardian{37, 250, 1, false};
	const auto claims = [](int x, int y) {
		return y == 250 && (x == 36 || x == 37) ? HordeMelee::Overlap{1, false} : HordeMelee::Overlap{};
	};
	const auto current = HordeMelee::inspect(guardian, 0, 0, claims);
	EXPECT_EQ(current.count, 2);
	EXPECT_TRUE(HordeMelee::inspect(guardian, -1, 0, claims).allows(current.count));
	EXPECT_FALSE(HordeMelee::inspect(guardian, 0, 1, claims).allows(current.count));
	EXPECT_FALSE(HordeMelee::inspect(guardian, -1, 0, claims).allows(0));
	EXPECT_TRUE(HordeMelee::inspect(guardian, 0, -1, claims).allows(0));
	EXPECT_FALSE(HordeMelee::inspect(guardian, -1, 0, [](int x, int y) {
		return x == 36 && y == 250 ? HordeMelee::Overlap{1, true} : HordeMelee::Overlap{};
	}).allows(2));
}

TEST(HordeMeleeTest, HistoryAndTiesUseTheFootprintCenter)
{
	HordeMelee::Choice choice({37, 250, 1, false});
	choice.consider(0, -1, 100.0f);
	choice.consider(0, 1, 100.0f);
	EXPECT_EQ(choice.x, 37);
	EXPECT_EQ(choice.y, 249);
	HordeMelee::Choice diagonal({37, 250, 1, false});
	diagonal.consider(-1, 1, 100.0f);
	HordeMelee::Choice second({36, 251, 1, false});
	second.consider(-1, 1, 100.0f);
	HordeMelee::Choice third({35, 252, 1, false});
	third.consider(-1, 0, 100.0f);
	EXPECT_NE(third.x, diagonal.x);
	EXPECT_NE(third.x, second.x);
}

TEST(HordeMeleeTest, IgnoreContainerReservations)
{
	HordeMelee::Overlap overlap;
	overlap.addOwner(true, true);
	EXPECT_TRUE(overlap.allows(0));
	EXPECT_EQ(overlap.count, 0);
}

TEST(HordeMeleeTest, CountEveryOwnerAndPreserveAnyBlock)
{
	for (bool firstBlocked : {false, true})
	{
		HordeMelee::Overlap overlap;
		overlap.addOwner(false, firstBlocked);
		overlap.addOwner(false, !firstBlocked);
		EXPECT_EQ(overlap.count, 2);
		EXPECT_FALSE(overlap.allows(3));
	}
}

TEST(HordeMeleeTest, FrontMemberFreesItsOldGoalForTheNextMember)
{
	const CellReach::Footprint rear{87, 190, 1, false};
	int frontGoal = 89;
	const auto forward = [&] {
		return HordeMelee::inspect(rear, 1, 0, [&](int x, int) {
			return HordeMelee::Overlap{int(x >= frontGoal - 1 && x <= frontGoal), false};
		});
	};
	EXPECT_EQ(forward().count, 2);
	HordeMelee::Choice front({89, 190, 1, false});
	front.consider(1, 0, 100.0f);
	frontGoal = front.goal(89, 90);
	EXPECT_TRUE(forward().allows(0));
	HordeMelee::Choice stopped(rear);
	EXPECT_EQ(stopped.goal(87, 88), 87);
}
