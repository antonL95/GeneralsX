#include <gtest/gtest.h>
#include <algorithm>
#include <set>
#include <string>
#include <vector>

#include "GameLogic/RetailSkirmishBuildRules.h"

TEST(RetailSkirmishBuildRulesTest, HoldsHeroesUntilMidGame)
{
	EXPECT_FALSE(RetailSkirmishBuildRules::shouldRecruitHero(0, false));
	EXPECT_FALSE(RetailSkirmishBuildRules::shouldRecruitHero(0, true));
	EXPECT_FALSE(RetailSkirmishBuildRules::shouldRecruitHero(1, true));
	EXPECT_TRUE(RetailSkirmishBuildRules::shouldRecruitHero(1, false));
	EXPECT_TRUE(RetailSkirmishBuildRules::shouldRecruitHero(2, false));
}

TEST(RetailSkirmishBuildRulesTest, HoldsFortressExpansionsUntilMidGame)
{
	EXPECT_FALSE(RetailSkirmishBuildRules::shouldBuildFortressExpansion(0, 5, 10));
	EXPECT_FALSE(RetailSkirmishBuildRules::shouldBuildFortressExpansion(1, 1, 10));
	EXPECT_FALSE(RetailSkirmishBuildRules::shouldBuildFortressExpansion(1, 2, 1));
	EXPECT_TRUE(RetailSkirmishBuildRules::shouldBuildFortressExpansion(1, 2, 2));
	EXPECT_TRUE(RetailSkirmishBuildRules::shouldBuildFortressExpansion(2, 2, 2));
}

TEST(RetailSkirmishBuildRulesTest, SelectsPerCopyOpeningLayoutEntryByDescendingPriority)
{
	const int distinct[] = {100, 300, 200};
	EXPECT_EQ(RetailSkirmishBuildRules::selectOpeningLayoutIndex(distinct, 3, 0), 1);
	EXPECT_EQ(RetailSkirmishBuildRules::selectOpeningLayoutIndex(distinct, 3, 1), 2);
	EXPECT_EQ(RetailSkirmishBuildRules::selectOpeningLayoutIndex(distinct, 3, 2), 0);
	EXPECT_EQ(RetailSkirmishBuildRules::selectOpeningLayoutIndex(distinct, 3, 3), -1);
	EXPECT_EQ(RetailSkirmishBuildRules::selectOpeningLayoutIndex(distinct, 3, -1), -1);

	const int tied[] = {200, 300, 200};
	EXPECT_EQ(RetailSkirmishBuildRules::selectOpeningLayoutIndex(tied, 3, 0), 1);
	EXPECT_EQ(RetailSkirmishBuildRules::selectOpeningLayoutIndex(tied, 3, 1), 0);
	EXPECT_EQ(RetailSkirmishBuildRules::selectOpeningLayoutIndex(tied, 3, 2), 2);

	const int equal[] = {100, 100, 100};
	EXPECT_EQ(RetailSkirmishBuildRules::selectOpeningLayoutIndex(equal, 3, 0), 0);
	EXPECT_EQ(RetailSkirmishBuildRules::selectOpeningLayoutIndex(equal, 3, 1), 1);
	EXPECT_EQ(RetailSkirmishBuildRules::selectOpeningLayoutIndex(equal, 3, 2), 2);
}

TEST(RetailSkirmishBuildRulesTest, LimitsRushMilitaryBuildingsToOpeningLayout)
{
	EXPECT_EQ(RetailSkirmishBuildRules::desiredStructureCount(0, true, 0, 2, true), 0);
	EXPECT_EQ(RetailSkirmishBuildRules::desiredStructureCount(0, true, 2, 3, true), 2);
	EXPECT_EQ(RetailSkirmishBuildRules::desiredStructureCount(0, true, 3, 3, true), 2);
	EXPECT_EQ(RetailSkirmishBuildRules::desiredStructureCount(0, true, 4, 4, false), 4);
	EXPECT_EQ(RetailSkirmishBuildRules::desiredStructureCount(0, false, 0, 0, true), 1);
	EXPECT_EQ(RetailSkirmishBuildRules::desiredStructureCount(1, true, 0, 0, true), 2);
	EXPECT_EQ(RetailSkirmishBuildRules::desiredStructureCount(1, true, 0, 3, true), 3);
	EXPECT_EQ(RetailSkirmishBuildRules::desiredStructureCount(1, true, 0, 5, true), 3);
	EXPECT_EQ(RetailSkirmishBuildRules::desiredStructureCount(1, true, 0, 2, false), 0);
	EXPECT_EQ(RetailSkirmishBuildRules::effectiveStructureCount(0, 0), 0);
	EXPECT_EQ(RetailSkirmishBuildRules::effectiveStructureCount(1, 0), 1);
	EXPECT_EQ(RetailSkirmishBuildRules::effectiveStructureCount(0, 2), 2);
	EXPECT_EQ(RetailSkirmishBuildRules::effectiveStructureCount(1, 2), 3);
}

TEST(RetailSkirmishBuildRulesTest, FallsBackToCheaperUnitOnlyWhenArmyIsNeeded)
{
	EXPECT_TRUE(RetailSkirmishBuildRules::shouldFallBackToCheaperUnit(true));
	EXPECT_FALSE(RetailSkirmishBuildRules::shouldFallBackToCheaperUnit(false));
}

TEST(RetailSkirmishBuildRulesTest, MidGameFirstBuildingsOutrankUnitsAndReserveCash)
{
	EXPECT_FLOAT_EQ(RetailSkirmishBuildRules::buildingPriority(1, 0, true, false, 50.0f), 2000.0f);
	EXPECT_FLOAT_EQ(RetailSkirmishBuildRules::buildingPriority(1, 1, true, false, 50.0f), 25.0f);
	EXPECT_FLOAT_EQ(RetailSkirmishBuildRules::buildingPriority(0, 0, true, false, 50.0f), 50.0f);
	EXPECT_FLOAT_EQ(RetailSkirmishBuildRules::buildingPriority(1, 0, true, true, 50.0f), 50.0f);
	EXPECT_FALSE(RetailSkirmishBuildRules::canSpendAfterReserve(500, 300, 600, false));
	EXPECT_TRUE(RetailSkirmishBuildRules::canSpendAfterReserve(900, 300, 600, false));
	EXPECT_TRUE(RetailSkirmishBuildRules::canSpendAfterReserve(500, 300, 600, true));
	EXPECT_EQ(RetailSkirmishBuildRules::combineSpendingReserve(0, 600), 600u);
	EXPECT_EQ(RetailSkirmishBuildRules::combineSpendingReserve(600, 500), 500u);
	EXPECT_EQ(RetailSkirmishBuildRules::combineSpendingReserve(500, 800), 500u);
}

TEST(RetailSkirmishBuildRulesTest, ReservesCashForPendingLumberMills)
{
	EXPECT_TRUE(RetailSkirmishBuildRules::shouldReserveForLumberMill(false, true, 0, 2));
	EXPECT_TRUE(RetailSkirmishBuildRules::shouldReserveForLumberMill(false, true, 4, 6));
	EXPECT_FALSE(RetailSkirmishBuildRules::shouldReserveForLumberMill(false, true, 5, 10));
	EXPECT_FALSE(RetailSkirmishBuildRules::shouldReserveForLumberMill(false, true, 2, 3));
	EXPECT_FALSE(RetailSkirmishBuildRules::shouldReserveForLumberMill(true, true, 0, 5));
	EXPECT_FALSE(RetailSkirmishBuildRules::shouldReserveForLumberMill(false, false, 0, 5));
}

TEST(RetailSkirmishBuildRulesTest, EnforcesMinimumFarmSpacing)
{
	EXPECT_FALSE(RetailSkirmishBuildRules::isFarmSiteSpaced(0.0f, RetailSkirmishBuildRules::FARM_MIN_SPACING));
	EXPECT_FALSE(RetailSkirmishBuildRules::isFarmSiteSpaced(299.0f * 299.0f, RetailSkirmishBuildRules::FARM_MIN_SPACING));
	EXPECT_TRUE(RetailSkirmishBuildRules::isFarmSiteSpaced(300.0f * 300.0f, RetailSkirmishBuildRules::FARM_MIN_SPACING));
	EXPECT_TRUE(RetailSkirmishBuildRules::isFarmSiteSpaced(319.0f * 319.0f, RetailSkirmishBuildRules::FARM_MIN_SPACING));
	EXPECT_FALSE(RetailSkirmishBuildRules::isFarmSiteSpaced(119.0f * 119.0f, RetailSkirmishBuildRules::FARM_FALLBACK_SPACING));
	EXPECT_TRUE(RetailSkirmishBuildRules::isFarmSiteSpaced(120.0f * 120.0f, RetailSkirmishBuildRules::FARM_FALLBACK_SPACING));
}

TEST(RetailSkirmishBuildRulesTest, RushFarmRequestStaysOpenBelowFloorWithoutInterval)
{
	EXPECT_TRUE(RetailSkirmishBuildRules::isFarmDue(0, 0, 9, 9, 0.0f));
	EXPECT_TRUE(RetailSkirmishBuildRules::isFarmDue(0, 3, 9, 9, 1.0f));
	EXPECT_TRUE(RetailSkirmishBuildRules::isFarmDue(0, 8, 9, 9, 7.0f));
	EXPECT_FALSE(RetailSkirmishBuildRules::isFarmDue(0, 9, 9, 9, 100.0f));
	EXPECT_TRUE(RetailSkirmishBuildRules::isFarmDue(1, 5, 9, 11, 0.0f));
	EXPECT_FALSE(RetailSkirmishBuildRules::isFarmDue(1, 9, 9, 11, 30.0f));
	EXPECT_TRUE(RetailSkirmishBuildRules::isFarmDue(1, 9, 9, 11, 31.0f));
	EXPECT_FALSE(RetailSkirmishBuildRules::isFarmDue(1, 11, 9, 11, 100.0f));
}

TEST(RetailSkirmishBuildRulesTest, ScalesPostRushFarmCapFromMinimumFarms)
{
	EXPECT_EQ(RetailSkirmishBuildRules::farmPhaseCap(0, 9, 20), 9);
	EXPECT_EQ(RetailSkirmishBuildRules::farmPhaseCap(1, 9, 20), 11);
	EXPECT_EQ(RetailSkirmishBuildRules::farmPhaseCap(2, 9, 20), 13);
	EXPECT_EQ(RetailSkirmishBuildRules::farmPhaseCap(1, 4, 20), 7);
	EXPECT_EQ(RetailSkirmishBuildRules::farmPhaseCap(2, 4, 20), 10);
	EXPECT_EQ(RetailSkirmishBuildRules::farmPhaseCap(1, 9, 6), 6);
}

TEST(RetailSkirmishBuildRulesTest, TrainsAdditionalPortersInMidGameUpToFour)
{
	EXPECT_TRUE(RetailSkirmishBuildRules::shouldTrainDozer(0, 0, 0));
	EXPECT_FALSE(RetailSkirmishBuildRules::shouldTrainDozer(0, 1, 0));
	EXPECT_FALSE(RetailSkirmishBuildRules::shouldTrainDozer(0, 2, 0));
	EXPECT_TRUE(RetailSkirmishBuildRules::shouldTrainDozer(1, 2, 0));
	EXPECT_TRUE(RetailSkirmishBuildRules::shouldTrainDozer(1, 3, 0));
	EXPECT_FALSE(RetailSkirmishBuildRules::shouldTrainDozer(1, 4, 0));
	EXPECT_FALSE(RetailSkirmishBuildRules::shouldTrainDozer(1, 2, 1));
	EXPECT_EQ(RetailSkirmishBuildRules::porterReserveCost(true, 500), 500u);
	EXPECT_EQ(RetailSkirmishBuildRules::porterReserveCost(false, 500), 0u);
	EXPECT_TRUE(RetailSkirmishBuildRules::isCountedDozer(true, true, true, false));
	EXPECT_FALSE(RetailSkirmishBuildRules::isCountedDozer(true, true, false, false));
	EXPECT_FALSE(RetailSkirmishBuildRules::isCountedDozer(true, true, true, true));
	EXPECT_FALSE(RetailSkirmishBuildRules::isCountedDozer(true, false, false, true));
	EXPECT_TRUE(RetailSkirmishBuildRules::isCountedDozer(true, false, false, false));
	EXPECT_FALSE(RetailSkirmishBuildRules::isCountedDozer(false, false, false, false));
}

TEST(RetailSkirmishBuildRulesTest, StartsOneBuildPerFreeBuilderInPriorityOrder)
{
	struct Offer
	{
		int builderId;
		bool usesSavings;
	};
	struct Request
	{
		int id;
		float priority;
		unsigned int cost;
		std::vector<Offer> offers;
	};
	const auto runTick = [](std::vector<Request> requests, int freePorters, unsigned int& cash, unsigned int& savings) {
		std::stable_sort(requests.begin(), requests.end(), [](const Request& a, const Request& b) {
			return a.priority > b.priority;
		});
		std::set<int> used;
		std::vector<int> started;
		RetailSkirmishBuildRules::dispatchTickBuilds(
			requests,
			freePorters,
			[](Request&) { return 1; },
			[](Request& r) -> std::vector<Offer>& { return r.offers; },
			[&](const Request& r, const Offer& offer) {
				if (used.contains(offer.builderId))
					return false;
				if (!RetailSkirmishBuildRules::canAffordBuildOffer(cash, savings, r.cost, offer.usesSavings))
					return false;
				if (r.cost <= cash)
					cash -= r.cost;
				else
				{
					savings -= (r.cost - cash);
					cash = 0;
				}
				used.insert(offer.builderId);
				started.push_back(r.id);
				return true;
			});
		return started;
	};

	const std::vector<Request> twoPorterRequests = {
		{2, 1400.0f, 350u, {{1, false}, {2, false}}},
		{1, 2000.0f, 300u, {{1, false}, {2, false}}},
	};
	unsigned int cash = 4000u;
	unsigned int savings = 0u;
	EXPECT_EQ(runTick(twoPorterRequests, 2, cash, savings), (std::vector<int>{1, 2}));
	EXPECT_EQ(cash, 3350u);

	const std::vector<Request> onePorterRequests = {
		{2, 1400.0f, 350u, {{1, false}}},
		{1, 2000.0f, 300u, {{1, false}}},
	};
	cash = 4000u;
	savings = 0u;
	EXPECT_EQ(runTick(onePorterRequests, 1, cash, savings), (std::vector<int>{1}));
	EXPECT_EQ(cash, 3700u);

	cash = 400u;
	savings = 0u;
	EXPECT_EQ(runTick(twoPorterRequests, 2, cash, savings), (std::vector<int>{1}));
	EXPECT_EQ(cash, 100u);

	const std::vector<Request> savingsRequests = {
		{2, 1400.0f, 350u, {{1, true}, {2, true}}},
		{1, 2000.0f, 300u, {{1, false}, {2, false}}},
	};
	cash = 400u;
	savings = 250u;
	EXPECT_EQ(runTick(savingsRequests, 2, cash, savings), (std::vector<int>{1, 2}));
	EXPECT_EQ(cash, 0u);
	EXPECT_EQ(savings, 0u);
}

TEST(RetailSkirmishBuildRulesTest, HoldsProducerResearchUntilAfterRush)
{
	EXPECT_EQ(RetailSkirmishBuildRules::availableResearchSlots(0, 0), 0);
	EXPECT_EQ(RetailSkirmishBuildRules::availableResearchSlots(0, 1), 0);
	EXPECT_EQ(RetailSkirmishBuildRules::availableResearchSlots(1, 0), 1);
	EXPECT_EQ(RetailSkirmishBuildRules::availableResearchSlots(1, 1), 0);
	EXPECT_EQ(RetailSkirmishBuildRules::availableResearchSlots(2, 0), 3);
	EXPECT_EQ(RetailSkirmishBuildRules::availableResearchSlots(2, 2), 1);
}

TEST(RetailSkirmishBuildRulesTest, LimitsUnitTypeToConfiguredArmyShare)
{
	EXPECT_FALSE(RetailSkirmishBuildRules::withinArmyShareLimit(0, 10, 0.0f));
	EXPECT_TRUE(RetailSkirmishBuildRules::withinArmyShareLimit(0, 0, 10.0f));
	EXPECT_FALSE(RetailSkirmishBuildRules::withinArmyShareLimit(1, 0, 10.0f));
	EXPECT_TRUE(RetailSkirmishBuildRules::withinArmyShareLimit(0, 10, 10.0f));
	EXPECT_FALSE(RetailSkirmishBuildRules::withinArmyShareLimit(1, 10, 10.0f));
	EXPECT_TRUE(RetailSkirmishBuildRules::withinArmyShareLimit(2, 15, 20.0f));
	EXPECT_FALSE(RetailSkirmishBuildRules::withinArmyShareLimit(3, 15, 20.0f));
	EXPECT_TRUE(RetailSkirmishBuildRules::withinArmyShareLimit(5, 20, 30.0f));
	EXPECT_FALSE(RetailSkirmishBuildRules::withinArmyShareLimit(6, 20, 30.0f));
}

TEST(RetailSkirmishBuildRulesTest, ArmyMemberMatchesItsOwnButtonAndListedEquivalents)
{
	const std::vector<std::string> aiEquivalents = {"GoblinFighterHorde"};
	const std::vector<std::string> plainEquivalents;
	EXPECT_TRUE(RetailSkirmishBuildRules::armyMemberMatches("GoblinFighterHorde", "GoblinFighterHorde_AI", aiEquivalents));
	EXPECT_TRUE(RetailSkirmishBuildRules::armyMemberMatches("goblinfighterhorde_ai", "GoblinFighterHorde_AI", aiEquivalents));
	EXPECT_TRUE(RetailSkirmishBuildRules::armyMemberMatches("GoblinArcherHorde", "GoblinArcherHorde", plainEquivalents));
}

TEST(RetailSkirmishBuildRulesTest, ArmyMemberIgnoresVariantButtonsSharingItsEquivalent)
{
	const std::vector<std::string> aiEquivalents = {"GoblinFighterHorde"};
	const std::vector<std::string> plainEquivalents;
	EXPECT_FALSE(RetailSkirmishBuildRules::armyMemberMatches("GoblinFighterHorde_They", "GoblinFighterHorde_AI", aiEquivalents));
	EXPECT_FALSE(RetailSkirmishBuildRules::armyMemberMatches("GoblinFighterHordeInn", "GoblinFighterHorde_AI", aiEquivalents));
	EXPECT_FALSE(RetailSkirmishBuildRules::armyMemberMatches("GoblinArcherHorde_FromDefectedLair", "GoblinArcherHorde", plainEquivalents));
}

TEST(RetailSkirmishBuildRulesTest, AiCapturesFlagsIntoShroudButOtherPowersNeedVisibleTargets)
{
	EXPECT_FALSE(RetailSkirmishBuildRules::aiSpecialPowerNeedsVisibleTarget(true));
	EXPECT_TRUE(RetailSkirmishBuildRules::aiSpecialPowerNeedsVisibleTarget(false));
}

TEST(RetailSkirmishBuildRulesTest, FlagSquadIsHeldWhenOrderedOrActivelyCapturing)
{
	EXPECT_FALSE(RetailSkirmishBuildRules::shouldKeepFlagSquad(0, false));
	EXPECT_TRUE(RetailSkirmishBuildRules::shouldKeepFlagSquad(0, true));
	EXPECT_TRUE(RetailSkirmishBuildRules::shouldKeepFlagSquad(1, false));
	EXPECT_TRUE(RetailSkirmishBuildRules::shouldKeepFlagSquad(3, true));
}

TEST(RetailSkirmishBuildRulesTest, CaptureFlagCandidateRequiresLandReachability)
{
	EXPECT_TRUE(RetailSkirmishBuildRules::isCaptureFlagCandidate(true, true, false, true));
	EXPECT_FALSE(RetailSkirmishBuildRules::isCaptureFlagCandidate(true, true, false, false));
	EXPECT_FALSE(RetailSkirmishBuildRules::isCaptureFlagCandidate(true, true, true, true));
	EXPECT_FALSE(RetailSkirmishBuildRules::isCaptureFlagCandidate(true, false, false, true));
	EXPECT_FALSE(RetailSkirmishBuildRules::isCaptureFlagCandidate(false, true, false, true));
}

TEST(RetailSkirmishBuildRulesTest, EnforcesUnitShareLimitForShipsAndFlagLinkedProducers)
{
	EXPECT_TRUE(RetailSkirmishBuildRules::shouldEnforceUnitShareLimit(true, false));
	EXPECT_TRUE(RetailSkirmishBuildRules::shouldEnforceUnitShareLimit(false, true));
	EXPECT_TRUE(RetailSkirmishBuildRules::shouldEnforceUnitShareLimit(true, true));
	EXPECT_FALSE(RetailSkirmishBuildRules::shouldEnforceUnitShareLimit(false, false));
}

TEST(RetailSkirmishBuildRulesTest, FlagRecruitRequiresMinimumAgeSinceJoining)
{
	EXPECT_FALSE(RetailSkirmishBuildRules::isRecruitOldEnough(275, 275, 50));
	EXPECT_FALSE(RetailSkirmishBuildRules::isRecruitOldEnough(324, 275, 50));
	EXPECT_TRUE(RetailSkirmishBuildRules::isRecruitOldEnough(325, 275, 50));
	EXPECT_FALSE(RetailSkirmishBuildRules::isRecruitOldEnough(300, 310, 50));
}

TEST(RetailSkirmishBuildRulesTest, ShareLimitCountsQueuedUnitsWithOwnedUnits)
{
	EXPECT_TRUE(RetailSkirmishBuildRules::withinArmyShareLimit(
		RetailSkirmishBuildRules::totalOwnedAndQueued(0, 0), 15, 5.0f));
	EXPECT_FALSE(RetailSkirmishBuildRules::withinArmyShareLimit(
		RetailSkirmishBuildRules::totalOwnedAndQueued(0, 1), 15, 5.0f));
	EXPECT_TRUE(RetailSkirmishBuildRules::withinArmyShareLimit(
		RetailSkirmishBuildRules::totalOwnedAndQueued(1, 0), 21, 5.0f));
	EXPECT_FALSE(RetailSkirmishBuildRules::withinArmyShareLimit(
		RetailSkirmishBuildRules::totalOwnedAndQueued(1, 1), 21, 5.0f));
}

TEST(RetailSkirmishBuildRulesTest, RoamingDefenseSendsOnThreeFramesOfEveryThirtyFromThirtyEight)
{
	for (unsigned int frame : {38u, 39u, 40u, 68u, 69u, 70u, 998u})
		EXPECT_TRUE(RetailSkirmishBuildRules::isRoamDispatchFrame(frame)) << frame;
	for (unsigned int frame : {8u, 9u, 10u, 34u, 37u, 41u, 67u, 71u})
		EXPECT_FALSE(RetailSkirmishBuildRules::isRoamDispatchFrame(frame)) << frame;
}

TEST(RetailSkirmishBuildRulesTest, RoamingDefenseLeavesBusyUnitsAndTakesNoneTwice)
{
	EXPECT_TRUE(RetailSkirmishBuildRules::mayRoam(false, false));
	EXPECT_FALSE(RetailSkirmishBuildRules::mayRoam(true, false));
	EXPECT_FALSE(RetailSkirmishBuildRules::mayRoam(false, true));
}

TEST(RetailSkirmishBuildRulesTest, RoamingDefenseSendsNobodyToAFarmItNoLongerOwns)
{
	EXPECT_TRUE(RetailSkirmishBuildRules::isRoamDestination(true, true));
	EXPECT_FALSE(RetailSkirmishBuildRules::isRoamDestination(true, false));
	EXPECT_FALSE(RetailSkirmishBuildRules::isRoamDestination(false, true));
}

TEST(RetailSkirmishBuildRulesTest, ARoamCycleStartsOnItsFirstDispatchFrame)
{
	for (unsigned int frame : {38u, 68u, 98u})
		EXPECT_TRUE(RetailSkirmishBuildRules::startsRoamCycle(frame)) << frame;
	for (unsigned int frame : {8u, 39u, 40u, 69u})
		EXPECT_FALSE(RetailSkirmishBuildRules::startsRoamCycle(frame)) << frame;
}
