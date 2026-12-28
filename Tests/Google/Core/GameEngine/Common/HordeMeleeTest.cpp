#include <cmath>
#include <deque>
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

TEST(HordeMeleeTest, ACellTheStepDidNotReachIsNotVisited)
{
	struct Cell { int x, y; };
	std::deque<Cell> history{{36, 250}, {37, 251}};
	HordeMelee::forgetUnreachedCell(history, CellReach::Footprint{37, 251, 1, false});
	ASSERT_EQ(history.size(), 2u);
	HordeMelee::forgetUnreachedCell(history, CellReach::Footprint{36, 251, 1, false});
	ASSERT_EQ(history.size(), 1u);
	EXPECT_EQ(history.back().x, 36);
}

TEST(HordeMeleeTest, AVisitedCellIsFreeAgainAfterFourLogicFrames)
{
	std::deque<HordeMelee::VisitedCell> history;
	HordeMelee::rememberCell(history, {36, 250, 100});
	for (unsigned int frame = 100; frame <= 104; ++frame)
		EXPECT_TRUE(HordeMelee::visitedRecently(history, 36, 250, frame)) << frame;
	EXPECT_FALSE(HordeMelee::visitedRecently(history, 36, 250, 105));
	EXPECT_FALSE(HordeMelee::visitedRecently(history, 36, 251, 101));
}

TEST(HordeMeleeTest, AnUnreachedVisitDoesNotPushOutAnOlderOne)
{
	std::deque<HordeMelee::VisitedCell> history;
	for (int x = 0; x < 5; ++x)
		HordeMelee::rememberCell(history, {x, 250, 100u + x / 2});
	HordeMelee::forgetUnreachedCell(history, CellReach::Footprint{3, 250, 1, false});
	ASSERT_EQ(history.size(), 4u);
	EXPECT_TRUE(HordeMelee::visitedRecently(history, 0, 250, 104));
	HordeMelee::rememberCell(history, {9, 250, 105});
	EXPECT_EQ(history.front().x, 2);
}

TEST(HordeMeleeTest, ARankThatMayNotAttackPicksNoVictimOnTheReservePass)
{
	using HordeMelee::OpeningAction;
	using HordeMelee::picksOpeningVictim;
	EXPECT_FALSE(picksOpeningVictim(false, OpeningAction::Reserve));
	EXPECT_TRUE(picksOpeningVictim(false, OpeningAction::Step));
	EXPECT_TRUE(picksOpeningVictim(false, OpeningAction::ReserveAndStep));
	EXPECT_TRUE(picksOpeningVictim(true, OpeningAction::Reserve));
}

TEST(HordeMeleeTest, AStepOfNoLengthMovesNobody)
{
	struct Point { float x, y, z; };
	EXPECT_FALSE(HordeMelee::movesMember(Point{105.0f, 105.0f, 0.0f}, Point{105.0f, 105.0f, 5.0f}));
	EXPECT_TRUE(HordeMelee::movesMember(Point{105.0f, 105.0f, 0.0f}, Point{105.0f, 106.0f, 0.0f}));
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

namespace
{
unsigned int drawThreeFrames() { return 3; }

void pauseOnce(HordeMelee::PauseSlot& slot)
{
	while (!slot.idle)
		slot.step(2, drawThreeFrames);
}

void release(HordeMelee::PauseSlot& slot)
{
	while (!slot.step(2, drawThreeFrames) || slot.idle)
		;
}
}

TEST(HordeMeleeTest, ThePauseAfterAnOpeningCommandStepsOnce)
{
	HordeMelee::PauseSlot slot;
	slot.openingCommand();
	EXPECT_FALSE(slot.inOpeningPause());
	pauseOnce(slot);
	EXPECT_TRUE(slot.inOpeningPause());
	release(slot);
	EXPECT_FALSE(slot.inOpeningPause());
	pauseOnce(slot);
	EXPECT_FALSE(slot.inOpeningPause());
}

TEST(HordeMeleeTest, ANewVictimWithoutAnOpeningCommandTakesTheOrdinaryPause)
{
	HordeMelee::PauseSlot slot;
	slot.openingCommand();
	slot = {};
	slot.reset(2);
	pauseOnce(slot);
	EXPECT_FALSE(slot.inOpeningPause());
}

TEST(HordeMeleeTest, AMemberThatJoinsDuringTheFightTakesTheOrdinaryPause)
{
	HordeMelee::PauseSlot slot;
	pauseOnce(slot);
	EXPECT_FALSE(slot.inOpeningPause());
}

TEST(HordeMeleeTest, AFreshOpeningAfterLeavingMeleeStepsAgain)
{
	HordeMelee::PauseSlot slot;
	slot.openingCommand();
	pauseOnce(slot);
	release(slot);
	slot = {};
	slot.openingCommand();
	pauseOnce(slot);
	EXPECT_TRUE(slot.inOpeningPause());
}

TEST(HordeMeleeTest, AnAttackEndsTheOpeningPause)
{
	HordeMelee::PauseSlot slot;
	slot.openingCommand();
	pauseOnce(slot);
	slot.attack(0);
	EXPECT_FALSE(slot.inOpeningPause());
	pauseOnce(slot);
	EXPECT_FALSE(slot.inOpeningPause());
}

TEST(HordeMeleeTest, AMemberInARankThatCannotAttackTakesThePauseButNotOverItsOwnAttack)
{
	using HordeMelee::takesMeleeTurn;
	EXPECT_TRUE(takesMeleeTurn(false, true, false));
	EXPECT_FALSE(takesMeleeTurn(false, true, true));
	EXPECT_FALSE(takesMeleeTurn(false, false, false));
	EXPECT_TRUE(takesMeleeTurn(true, false, true));
}

TEST(HordeMeleeTest, AnOutsideOrderAtTheTargetOfARunningMeleeRestartsTheClock)
{
	EXPECT_TRUE(HordeMelee::orderRestartsClock(true, true, true));
	EXPECT_FALSE(HordeMelee::orderRestartsClock(false, true, true));
	EXPECT_FALSE(HordeMelee::orderRestartsClock(true, false, true));
	EXPECT_FALSE(HordeMelee::orderRestartsClock(true, true, false));
}

TEST(HordeMeleeTest, AMemberWhoseClockRestartsInHisPauseStepsForTheWholeDelayAgain)
{
	const auto draw = [] { return 12u; };
	HordeMelee::PauseSlot slot;
	slot.openingCommand();
	slot.reset(10);
	for (int frame = 0; frame < 10; ++frame)
		EXPECT_TRUE(slot.step(10, draw));
	EXPECT_FALSE(slot.step(10, draw));
	slot.reset(10);
	EXPECT_TRUE(slot.opening);
	for (int frame = 0; frame < 10; ++frame)
		EXPECT_TRUE(slot.step(10, draw));
	EXPECT_FALSE(slot.step(10, draw));
}

TEST(HordeMeleeTest, AMemberOfAHeldRankStrikesOnlyABuildingHeTouches)
{
	const HordeMelee::HeldRank held{true, true, false, true, true};
	EXPECT_TRUE(held.mayStrike());
	EXPECT_TRUE(held.strikes(true));
	EXPECT_FALSE(held.strikes(false));
	const auto mayStrikeWith = [&](auto change) {
		auto other = held;
		change(other);
		return other.mayStrike() || other.strikes(true);
	};
	EXPECT_FALSE(mayStrikeWith([](auto& rank) { rank.amoebaPause = false; }));
	EXPECT_FALSE(mayStrikeWith([](auto& rank) { rank.oneMemberType = false; }));
	EXPECT_FALSE(mayStrikeWith([](auto& rank) { rank.bannerCarrier = true; }));
	EXPECT_FALSE(mayStrikeWith([](auto& rank) { rank.meleeWeapon = false; }));
	EXPECT_FALSE(mayStrikeWith([](auto& rank) { rank.standingBuilding = false; }));
}

TEST(HordeMeleeTest, AMemberOfAHeldRankWhoStrikesABuildingStaysInTheMelee)
{
	const HordeMelee::HeldRank held{true, true, false, true, true};
	EXPECT_TRUE(HordeMelee::takesMeleeTurn(held.mayStrike(), true, true));
	EXPECT_FALSE(HordeMelee::takesMeleeTurn(HordeMelee::HeldRank{}.mayStrike(), true, true));
}

TEST(HordeMeleeTest, AMemberOutOfReachOfABuildingStepsInsteadOfClosingInToAttack)
{
	using HordeMelee::stepsBeforeAttack;
	EXPECT_TRUE(stepsBeforeAttack(false, true, true));
	EXPECT_FALSE(stepsBeforeAttack(false, false, true));
	EXPECT_TRUE(stepsBeforeAttack(true, false, true));
	EXPECT_TRUE(stepsBeforeAttack(false, false, false));
}

TEST(HordeMeleeTest, ThePauseCommandTakesTheFirstStepOfASleepingMemberOnce)
{
	using HordeMelee::hordeTakesOpeningPauseStep;
	EXPECT_TRUE(hordeTakesOpeningPauseStep(false, false, true, false));
	EXPECT_FALSE(hordeTakesOpeningPauseStep(false, false, true, true));
	EXPECT_FALSE(hordeTakesOpeningPauseStep(false, true, true, false));
	EXPECT_FALSE(hordeTakesOpeningPauseStep(false, false, false, false));
}

TEST(HordeMeleeTest, AMemberWhoseOpeningStepBringsHimIntoReachStrikesWithoutWaitingForHisHorde)
{
	const HordeMelee::OpeningArrival arrived{true, true, true, true, true};
	EXPECT_TRUE(HordeMelee::strikesOnArrival(arrived));
	const auto strikesWith = [&](auto change) {
		auto arrival = arrived;
		change(arrival);
		return HordeMelee::strikesOnArrival(arrival);
	};
	EXPECT_FALSE(strikesWith([](auto& arrival) { arrival.steppedThisFrame = false; }));
	EXPECT_FALSE(strikesWith([](auto& arrival) { arrival.idle = false; }));
	EXPECT_FALSE(strikesWith([](auto& arrival) { arrival.rankMayAttack = false; }));
	EXPECT_FALSE(strikesWith([](auto& arrival) { arrival.victimAlive = false; }));
	EXPECT_FALSE(strikesWith([](auto& arrival) { arrival.inContactReach = false; }));
}

namespace
{
using HordeMelee::OpeningWalk;
constexpr OpeningWalk::Spot STAND{100.0f, 50.0f};
constexpr OpeningWalk::Spot NEARER{94.0f, 50.0f};
constexpr OpeningWalk::Spot PLACE{88.0f, 50.0f};

OpeningWalk stepping(bool thrown = false, bool mixedRanks = false)
{
	OpeningWalk walk;
	walk.mixedRanks = mixedRanks;
	walk.takeStep(STAND, PLACE, thrown);
	return walk;
}
}

TEST(HordeMeleeTest, ARealOpeningStepOfThisFrameCountsAsArrival)
{
	using HordeMelee::arrivesByOpeningStep;
	EXPECT_TRUE(arrivesByOpeningStep(stepping(), true, false, NEARER));
	EXPECT_TRUE(arrivesByOpeningStep(stepping(), true, false, PLACE));
	EXPECT_FALSE(arrivesByOpeningStep(stepping(), false, false, NEARER));
}

namespace
{
struct SleepyBody
{
	static constexpr int MOTIVE_FRAMES = 2;
	int motiveUntil = 0;
	bool asleep = true;

	bool strideAt(int frame)
	{
		motiveUntil = frame + MOTIVE_FRAMES;
		asleep = false;
		return true;
	}

	bool placeAt(int frame)
	{
		if (HordeMelee::wakesToArrive(true, true, false))
			asleep = false;
		const bool updated = !asleep;
		asleep = motiveUntil <= frame;
		return updated;
	}
};
}

TEST(HordeMeleeTest, AManPlacedOnAMovingSlotArrivesInThatFrameHoweverOftenHeWasPlacedBefore)
{
	SleepyBody body;
	EXPECT_TRUE(body.strideAt(10));
	EXPECT_TRUE(body.placeAt(11));
	EXPECT_TRUE(body.placeAt(12));
	EXPECT_TRUE(body.placeAt(13));
	EXPECT_TRUE(body.placeAt(14));
	SleepyBody restedSinceSpawn;
	EXPECT_TRUE(restedSinceSpawn.placeAt(20));
}

TEST(HordeMeleeTest, OnlyAStandingManWhoTookHisOpeningStepIsWokenForTheArrival)
{
	EXPECT_TRUE(HordeMelee::wakesToArrive(true, true, false));
	EXPECT_FALSE(HordeMelee::wakesToArrive(false, true, false));
	EXPECT_FALSE(HordeMelee::wakesToArrive(true, false, false));
	EXPECT_FALSE(HordeMelee::wakesToArrive(true, true, true));
}

TEST(HordeMeleeTest, ARefusedOpeningStepIsNoArrivalEvenWhenTheVictimWalksIn)
{
	EXPECT_FALSE(HordeMelee::arrivesByOpeningStep({}, true, false, NEARER));
}

TEST(HordeMeleeTest, AStrideCancelledByAnOpposingPushIsNoArrival)
{
	using HordeMelee::arrivesByOpeningStep;
	EXPECT_FALSE(arrivesByOpeningStep(stepping(), true, false, STAND));
	EXPECT_FALSE(arrivesByOpeningStep(stepping(), true, false, {103.0f, 50.0f}));
	EXPECT_FALSE(arrivesByOpeningStep(stepping(), true, false, {100.0f, 56.0f}));
}

TEST(HordeMeleeTest, APushedOrThrownManDoesNotArriveByHisOpeningStep)
{
	using HordeMelee::arrivesByOpeningStep;
	EXPECT_FALSE(arrivesByOpeningStep({}, true, true, NEARER));
	EXPECT_FALSE(arrivesByOpeningStep(stepping(), true, true, NEARER));
	EXPECT_FALSE(arrivesByOpeningStep(stepping(true), true, false, NEARER));
}

TEST(HordeMeleeTest, AHordeThatHadMixedRanksWhenHeSteppedDoesNotStrikeOnArrivalAfterTheLastManOfOneRankDied)
{
	EXPECT_FALSE(HordeMelee::arrivesByOpeningStep(stepping(false, true), true, false, NEARER));
}

TEST(HordeMeleeTest, AMemberThatUpdatesBeforeItsHordeStepsOnceInThePauseAndNotAtRelease)
{
	EXPECT_TRUE(HordeMelee::updatesBeforeHorde(7, 9));
	EXPECT_FALSE(HordeMelee::updatesBeforeHorde(11, 9));
	for (const bool before : {false, true})
	{
		HordeMelee::PauseSlot slot;
		slot.openingCommand();
		bool sleeping = true;
		for (int frame = 0; frame < 8; ++frame)
		{
			const auto ownStep = [&] {
				return !sleeping && slot.inOpeningPause() &&
					!HordeMelee::leavesOpeningStepToHorde(false, slot.inOpeningPause(), before);
			};
			int steps = before && ownStep() ? 1 : 0;
			const bool wasPaused = slot.idle;
			const bool released = slot.step(0, drawThreeFrames) && wasPaused;
			const bool paused = slot.inOpeningPause();
			if (HordeMelee::hordeTakesOpeningPauseStep(before, wasPaused, paused, false))
				++steps;
			if (!before && ownStep() && wasPaused)
				++steps;
			sleeping = !paused;
			if (released)
			{
				EXPECT_EQ(steps, 0) << before << " " << frame;
				break;
			}
			EXPECT_EQ(steps, slot.idle ? 1 : 0) << before << " " << frame;
		}
	}
}

TEST(HordeMeleeTest, AMemberTheHordeLeavesOutOfThePauseSteersItself)
{
	for (const bool before : {false, true})
	{
		HordeMelee::PauseSlot slot;
		slot.openingCommand();
		slot.hordeLeftOut(before);
		pauseOnce(slot);
		EXPECT_TRUE(slot.inOpeningPause()) << before;
		slot.hordeLeftOut(before);
		EXPECT_EQ(slot.inOpeningPause(), !before) << before;
		EXPECT_EQ(HordeMelee::leavesOpeningStepToHorde(false, slot.inOpeningPause(), before), false) << before;
	}
}

TEST(HordeMeleeTest, TheHordeStepsAPausedMemberOnlyWhenItsOwnUpdateWouldMoveIt)
{
	using HordeMelee::maySteerForHorde;
	EXPECT_TRUE(maySteerForHorde(true, false, false, false));
	EXPECT_FALSE(maySteerForHorde(false, false, false, false));
	EXPECT_FALSE(maySteerForHorde(true, true, false, false));
	EXPECT_FALSE(maySteerForHorde(true, false, true, false));
	EXPECT_FALSE(maySteerForHorde(true, false, false, true));
}

TEST(HordeMeleeTest, TheOpeningStepStopsAtTheMembersSpeed)
{
	struct Point
	{
		float x;
		float y;
	};
	const auto root = [](float value) { return std::sqrt(value); };
	const Point diagonal = HordeMelee::openingStep(Point{375.0f, 3675.0f}, Point{385.0f, 3685.0f}, 12.0f, root);
	EXPECT_NEAR(diagonal.x, 383.485f, 0.001f);
	EXPECT_NEAR(diagonal.y, 3683.485f, 0.001f);
	const Point backwards = HordeMelee::openingStep(Point{2175.0f, 1900.0f}, Point{2165.0f, 1890.0f}, 12.0f, root);
	EXPECT_NEAR(backwards.x, 2166.515f, 0.001f);
	EXPECT_NEAR(backwards.y, 1891.515f, 0.001f);
	const Point straight = HordeMelee::openingStep(Point{375.0f, 3675.0f}, Point{385.0f, 3675.0f}, 12.0f, root);
	EXPECT_EQ(straight.x, 385.0f);
	EXPECT_EQ(straight.y, 3675.0f);
}

TEST(HordeMeleeTest, AMemberInAPocketAtATowerMayStepStraightBack)
{
	struct Point { float x, y; };
	const Point tower{0.0f, 0.0f};
	const Point member{40.0f, 0.0f};
	const Point back{50.0f, 0.0f};
	const auto rejects = [&](bool structure, float limitCos) {
		return HordeMelee::angleRejectsStep(member, back, tower, 30.0f, structure, limitCos,
			[](float value) { return std::sqrt(value); });
	};
	EXPECT_FALSE(rejects(true, -0.17f));
	EXPECT_TRUE(rejects(false, -0.17f));
	EXPECT_TRUE(rejects(false, -0.316f));
	EXPECT_FALSE(rejects(false, -0.317f));
}
