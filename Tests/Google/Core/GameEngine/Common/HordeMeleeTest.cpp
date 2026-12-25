#include <cmath>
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

TEST(HordeMeleeTest, PauseRequiresPrimaryMeleeWeaponAndAmoebaContain)
{
	EXPECT_TRUE(HordeMelee::usesPause(true, true));
	EXPECT_FALSE(HordeMelee::usesPause(false, true));
	EXPECT_FALSE(HordeMelee::usesPause(true, false));
	EXPECT_FALSE(HordeMelee::usesPause(false, false));
}

TEST(HordeMeleeTest, PauseSlotHoldsBackFreshSpawnAndCyclesAfterDelayUntilIdle)
{
	HordeMelee::PauseSlot fresh;
	int draws = 0;
	auto drawTwelve = [&]() -> unsigned int {
		++draws;
		return 12;
	};
	for (int frame = 0; frame < 12; ++frame)
	{
		EXPECT_FALSE(fresh.step(10, drawTwelve));
		EXPECT_TRUE(fresh.idle);
	}
	EXPECT_EQ(draws, 1);
	EXPECT_TRUE(fresh.step(10, drawTwelve));
	EXPECT_FALSE(fresh.idle);
	EXPECT_EQ(fresh.countdown, 10u);
	for (int frame = 0; frame < 10; ++frame)
	{
		EXPECT_TRUE(fresh.step(10, drawTwelve));
		EXPECT_FALSE(fresh.idle);
	}
	EXPECT_FALSE(fresh.step(10, drawTwelve));
	EXPECT_TRUE(fresh.idle);
	EXPECT_EQ(draws, 2);

	HordeMelee::PauseSlot approached;
	approached.reset(10);
	for (int frame = 0; frame < 10; ++frame)
	{
		EXPECT_TRUE(approached.step(10, drawTwelve));
		EXPECT_FALSE(approached.idle);
	}
	EXPECT_FALSE(approached.step(10, drawTwelve));
	EXPECT_TRUE(approached.idle);

	approached.reset(10);
	EXPECT_FALSE(approached.idle);
	EXPECT_EQ(approached.countdown, 10u);
}

TEST(HordeMeleeTest, OpeningFrameStepsBeforePauseBeginsOnNextFrame)
{
	HordeMelee::PauseSlot fresh;
	int draws = 0;
	auto drawTen = [&]() -> unsigned int {
		++draws;
		return 10;
	};
	EXPECT_TRUE(HordeMelee::stepWithoutPause(true, fresh, 10, drawTen));
	EXPECT_FALSE(fresh.idle);
	EXPECT_EQ(fresh.countdown, 0u);
	EXPECT_EQ(draws, 0);

	EXPECT_FALSE(HordeMelee::stepWithoutPause(false, fresh, 10, drawTen));
	EXPECT_TRUE(fresh.idle);
	EXPECT_EQ(draws, 1);
}

TEST(HordeMeleeTest, ReserveOnEntryAndStepOnTheNextUpdateBeforePausing)
{
	using HordeMelee::OpeningAction;
	EXPECT_EQ(HordeMelee::openingAction(false, false, false), OpeningAction::Reserve);
	EXPECT_EQ(HordeMelee::openingAction(true, true, false), OpeningAction::Step);
	EXPECT_EQ(HordeMelee::openingAction(true, false, false), OpeningAction::Normal);
	EXPECT_EQ(HordeMelee::openingAction(false, false, true), OpeningAction::ReserveAndStep);
	EXPECT_EQ(HordeMelee::openingAction(true, true, true), OpeningAction::Normal);
}

TEST(HordeMeleeTest, OpeningStepCanOrderAnAttackAsSoonAsTheMemberReachesContact)
{
	using HordeMelee::OpeningAction;
	const CellReach::Footprint target{30, 370, 1, false};
	const auto contact = [&](int x) {
		return CellReach::memberMeleeContact({x, 370, 1, false}, target, 30.0f, 10.0f,
			std::ceil);
	};
	EXPECT_FALSE(HordeMelee::canAttackAfterOpeningStep(OpeningAction::Step, contact(35)));
	EXPECT_TRUE(HordeMelee::canAttackAfterOpeningStep(OpeningAction::Step, contact(34)));
	EXPECT_FALSE(HordeMelee::canAttackAfterOpeningStep(OpeningAction::ReserveAndStep, contact(34)));
	EXPECT_FALSE(HordeMelee::canAttackAfterOpeningStep(OpeningAction::Reserve, contact(34)));
}

TEST(HordeMeleeTest, OpeningPauseEndsAtReleaseAndDoesNotReturnInLaterCycles)
{
	HordeMelee::PauseSlot slot;
	slot.reset(2);
	auto drawThree = []() -> unsigned int { return 3; };
	EXPECT_FALSE(slot.inOpeningPause());
	EXPECT_TRUE(slot.step(2, drawThree));
	EXPECT_TRUE(slot.step(2, drawThree));
	for (int frame = 0; frame < 3; ++frame)
	{
		EXPECT_FALSE(slot.step(2, drawThree));
		EXPECT_TRUE(slot.inOpeningPause());
	}
	EXPECT_TRUE(slot.step(2, drawThree));
	EXPECT_FALSE(slot.inOpeningPause());
	EXPECT_TRUE(slot.step(2, drawThree));
	EXPECT_TRUE(slot.step(2, drawThree));
	EXPECT_FALSE(slot.step(2, drawThree));
	EXPECT_TRUE(slot.idle);
	EXPECT_FALSE(slot.inOpeningPause());
}

TEST(HordeMeleeTest, AnAttackEndsTheOpeningPause)
{
	HordeMelee::PauseSlot slot;
	auto drawThree = []() -> unsigned int { return 3; };
	EXPECT_FALSE(slot.step(0, drawThree));
	EXPECT_TRUE(slot.inOpeningPause());
	slot.attack(0);
	EXPECT_FALSE(slot.inOpeningPause());
	EXPECT_FALSE(slot.step(0, drawThree));
	EXPECT_TRUE(slot.idle);
	EXPECT_FALSE(slot.inOpeningPause());
}

TEST(HordeMeleeTest, ThePauseCommandTakesTheFirstStepOfASleepingMemberOnce)
{
	HordeMelee::PauseSlot slot;
	auto drawThree = []() -> unsigned int { return 3; };
	const bool wasIdle = slot.idle;
	EXPECT_FALSE(slot.step(10, drawThree));
	EXPECT_TRUE(HordeMelee::takesOpeningPauseStepNow(wasIdle, slot.inOpeningPause(), false));
	EXPECT_FALSE(HordeMelee::takesOpeningPauseStepNow(wasIdle, slot.inOpeningPause(), true));
	const bool stillIdle = slot.idle;
	EXPECT_FALSE(slot.step(10, drawThree));
	EXPECT_FALSE(HordeMelee::takesOpeningPauseStepNow(stillIdle, slot.inOpeningPause(), false));
	EXPECT_FALSE(HordeMelee::takesOpeningPauseStepNow(false, false, false));
}
