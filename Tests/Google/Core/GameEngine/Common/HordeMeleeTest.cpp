#include <gtest/gtest.h>
#include "Common/HordeFormation.h"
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

TEST(HordeMeleeTest, IdleMembersWalkExplicitGoalsAtTheirOwnSpeed)
{
	const float diagonal = 14.1421356f;
	const float first = HordeMelee::walkMemberGoal(true, true) ? HordeLayout::footDirectSlotStep(diagonal, 9.0f) : diagonal;
	EXPECT_FLOAT_EQ(first, 9.0f);
	EXPECT_FLOAT_EQ(HordeLayout::footDirectSlotStep(diagonal - first, 9.0f), diagonal - 9.0f);
	EXPECT_FALSE(HordeMelee::walkMemberGoal(false, true));
	EXPECT_FALSE(HordeMelee::walkMemberGoal(true, false));
}

TEST(HordeMeleeTest, RecheckMovingMembersAfterPhysicsOnTheArrivalFrame)
{
	const CellReach::Footprint victim{30, 250, 1, false};
	int attackFrame = -1;
	for (int frame = 17; frame <= 18; ++frame)
	{
		const CellReach::Footprint member{51 - frame, 250, 1, false};
		if (HordeMelee::checkArrival(true, true, true) && member.within(victim, 1))
			attackFrame = frame;
	}
	EXPECT_EQ(attackFrame, 18);
	EXPECT_FALSE(HordeMelee::checkArrival(false, true, true));
	EXPECT_FALSE(HordeMelee::checkArrival(true, false, true));
	EXPECT_FALSE(HordeMelee::checkArrival(true, true, false));
}
