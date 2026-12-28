#include <cmath>
#include <sstream>
#include <string>
#include <vector>
#include <gtest/gtest.h>

#include "Common/HordeFormation.h"
#include "Common/HordePlacement.h"
#include "Common/HordeEngagement.h"
#include "GameLogic/RouteMapView.h"

TEST(HordeFormation, IdleBowBoxUsesForwardReachInsteadOfDiagonal)
{
	const float reach = HordeLayout::bowReach(250, 30, 8);
	EXPECT_FALSE(HordeLayout::idleBowInRange(300.f * 300.f, reach, true));
	EXPECT_TRUE(HordeLayout::idleBowInRange(285.f * 285.f, reach, true));
	EXPECT_FALSE(HordeLayout::idleBowInRange(75.f * 75.f, reach, false));
}

TEST(HordeFormation, ScansStanceAndJoiningMembersDoNotReleaseFreshBows)
{
	HordeOrderHistory history;
	const HordeAttackRanks bows{false, true};
	history.accept(false, true);
	history.accept(true, false);
	history.accept(false, false);
	EXPECT_FALSE(history.ordered);
	EXPECT_EQ(IdleBowAction::Wait, bows.idleBowAction(true, true, true, true, false, history.ordered));
}

TEST(HordeFormation, CompletedMoveAllowsOrderedApproachAfterLoad)
{
	struct Snapshot
	{
		bool loading = false;
		bool saved = false;
		void xferBool(bool* value)
		{
			if (loading)
				*value = saved;
			else
				saved = *value;
		}
	} snapshot;
	HordeOrderHistory history;
	history.accept(true, true);
	history.accept(false, false);
	history.xfer(&snapshot);
	HordeOrderHistory restored;
	snapshot.loading = true;
	restored.xfer(&snapshot);
	ASSERT_TRUE(restored.ordered);
	const HordeAttackRanks bows{false, true};
	const auto action = bows.idleBowAction(true, true, true, true, false, restored.ordered);
	EXPECT_EQ(IdleBowAction::Approach, action);
	EXPECT_TRUE(HordeLayout::useOrderedBowReach(action == IdleBowAction::Approach, true, true));
	const auto point = HordeBowBox{30, 50, 258}.destination({1900, 1300}, {1600, 1300}, 10);
	EXPECT_FLOAT_EQ(1615.f, point.x);
}

TEST(HordeFormation, IdleHumanBowsWaitAndReacquireWithoutPursuit)
{
	const HordeAttackRanks bows{false, true};
	for (float distance : {300.f, 75.f, 300.f, 50.f})
	{
		const auto action = bows.idleBowAction(true, true, true, true, distance <= 250.f);
		EXPECT_EQ(distance < 250.f ? IdleBowAction::Fire : IdleBowAction::Wait, action);
	}
}

TEST(HordeFormation, IdleBowRestrictionExcludesOtherOrdersOwnersAndRanks)
{
	const HordeAttackRanks bows{false, true};
	EXPECT_EQ(IdleBowAction::Normal, bows.idleBowAction(false, true, true, true, false));
	EXPECT_EQ(IdleBowAction::Normal, bows.idleBowAction(true, false, true, true, false));
	EXPECT_EQ(IdleBowAction::Normal, bows.idleBowAction(true, true, false, true, false));
	EXPECT_EQ(IdleBowAction::Normal, bows.idleBowAction(true, true, true, false, false));
	for (const auto ranks : {HordeAttackRanks{true, false}, HordeAttackRanks{true, true}, HordeAttackRanks{}})
		EXPECT_EQ(IdleBowAction::Normal, ranks.idleBowAction(true, true, true, true, false));
}

namespace
{
std::vector<std::string> tokens(const std::string& line)
{
	std::string spaced = line;
	for (char& character : spaced)
	{
		if (character == ':' || character == '=' || character == '\t')
			character = ' ';
	}
	std::istringstream stream(spaced);
	std::vector<std::string> result;
	for (std::string token; stream >> token;)
		result.push_back(token);
	return result;
}

HordeRankInfo rank(const std::string& line)
{
	HordeRankInfo result;
	EXPECT_TRUE(HordeAttributes::parseRankInfo(tokens(line), result)) << line;
	return result;
}
}

TEST(HordeFormation, ParsesRankInfoWithLeadersAndWeaponConditions)
{
	const HordeRankInfo parsed = rank("RankNumber:2 UnitType:GondorFighter Position:X:30 Y:0 Leader 1 0\tPosition:X:30 Y:-20 Leader 1 2 RevokedWeaponCondition:WEAPONSET_TOGGLE_1 GrantedWeaponCondition:WEAPONSET_TOGGLE_2");
	EXPECT_EQ(parsed.rankNumber, 2);
	EXPECT_EQ(parsed.unitType, "GondorFighter");
	ASSERT_EQ(parsed.positions.size(), 2u);
	EXPECT_FLOAT_EQ(parsed.positions[1].point.x, 30.0f);
	EXPECT_FLOAT_EQ(parsed.positions[1].point.y, -20.0f);
	EXPECT_TRUE(parsed.positions[0].hasLeader);
	EXPECT_EQ(parsed.positions[1].leaderRank, 1);
	EXPECT_EQ(parsed.positions[1].leaderIndex, 2);
	EXPECT_EQ(parsed.revokedWeaponCondition, "WEAPONSET_TOGGLE_1");
	EXPECT_EQ(parsed.grantedWeaponCondition, "WEAPONSET_TOGGLE_2");
}

TEST(HordeFormation, AcceptsTheSpacingAndCaseVariantsOfTheCorpus)
{
	EXPECT_EQ(rank("RankNumber:1 UnitType:A Position:X: 25 Y:-25").positions.size(), 1u);
	EXPECT_EQ(rank("RankNumber:1 UnitType:A Position X:25 Y:0").positions.size(), 1u);
	EXPECT_FLOAT_EQ(rank("RankNumber:1 UnitType:A Position:x:7.5 Y:1").positions[0].point.x, 7.5f);
	const HordeRankInfo empty = rank("RankNumber:3 UnitType:A RevokedWeaponCondition: Position:X:1 Y:2");
	EXPECT_TRUE(empty.revokedWeaponCondition.empty());
	EXPECT_EQ(empty.positions.size(), 1u);
	EXPECT_EQ(rank("RankNumber:1 UnitType:A Position:X:1 Y:2 RevokedWeaponCondition: WEAPONSET_TOGGLE_1").revokedWeaponCondition, "WEAPONSET_TOGGLE_1");
}

TEST(HordeFormation, RejectsMalformedRankInfo)
{
	HordeRankInfo result;
	EXPECT_FALSE(HordeAttributes::parseRankInfo(tokens("UnitType:A Position:X:1 Y:2"), result));
	EXPECT_FALSE(HordeAttributes::parseRankInfo(tokens("RankNumber:1 Position:X:1 Y:2"), result));
	EXPECT_FALSE(HordeAttributes::parseRankInfo(tokens("RankNumber:1 UnitType:A Position:X:1"), result));
	EXPECT_FALSE(HordeAttributes::parseRankInfo(tokens("RankNumber:1 UnitType:A Leader 1 0"), result));
	EXPECT_FALSE(HordeAttributes::parseRankInfo(tokens("RankNumber:one UnitType:A"), result));
	EXPECT_FALSE(HordeAttributes::parseRankInfo(tokens("RankNumber:1 UnitType:A Bogus:3"), result));
}

TEST(HordeFormation, ParsesBannerSplitAndComboAttributes)
{
	HordeBannerCarrierPosition banner;
	ASSERT_TRUE(HordeAttributes::parseBannerCarrierPosition(tokens("UnitType:GondorFighter Pos:X:70.0 Y:0.0"), banner));
	EXPECT_EQ(banner.unitType, "GondorFighter");
	EXPECT_FLOAT_EQ(banner.position.x, 70.0f);
	EXPECT_FALSE(HordeAttributes::parseBannerCarrierPosition(tokens("UnitType:GondorFighter"), banner));

	HordeSplit split;
	ASSERT_TRUE(HordeAttributes::parseSplit(tokens("SplitResult:ElfHorde\tUnitType:Elf RankNumber:2"), split));
	EXPECT_EQ(split.result, "ElfHorde");
	EXPECT_EQ(split.unitType, "Elf");
	EXPECT_EQ(split.rankNumber, 2);
	EXPECT_FALSE(HordeAttributes::parseSplit(tokens("UnitType:Elf"), split));

	HordeCombo combo;
	ASSERT_TRUE(HordeAttributes::parseCombo(tokens("Target:Archers Result:ComboHorde InitiateVoice:Cheer"), combo));
	EXPECT_EQ(combo.initiateVoice, "Cheer");
	EXPECT_FALSE(HordeAttributes::parseCombo(tokens("Target:Archers"), combo));
}

TEST(HordeFormation, OrdersSlotsByRankNumberAndKeepsDeclarationOrderWithinARank)
{
	HordeLayout layout;
	layout.addRank(rank("RankNumber:2 UnitType:B Position:X:10 Y:0"));
	layout.addRank(rank("RankNumber:1 UnitType:A Position:X:50 Y:0 Position:X:50 Y:20"));
	layout.addRank(rank("RankNumber:2 UnitType:C Position:X:10 Y:20"));
	ASSERT_EQ(layout.slots().size(), 4u);
	EXPECT_EQ(layout.slots()[0].unitType, "A");
	EXPECT_EQ(layout.slots()[1].index, 1);
	EXPECT_EQ(layout.slots()[2].unitType, "B");
	EXPECT_EQ(layout.slots()[3].unitType, "C");
	EXPECT_EQ(layout.slots()[0].rankInfoIndex, 1u);
	EXPECT_EQ(layout.slots()[1].rankInfoIndex, 1u);
	EXPECT_EQ(layout.slots()[2].rankInfoIndex, 0u);
	EXPECT_EQ(layout.slots()[3].rankInfoIndex, 2u);
}

TEST(HordeFormation, AssignsMembersToMatchingSlotsThenAnyFreeSlot)
{
	HordeLayout layout;
	layout.addRank(rank("RankNumber:1 UnitType:Townsman Position:X:25 Y:-25 Position:X:25 Y:0"));
	layout.addRank(rank("RankNumber:2 UnitType:TownsWoman Position:X:25 Y:25"));
	layout.addPayload("townswoman", 1);
	layout.addPayload("Townsman", 3);
	const std::vector<HordeMemberSlot> members = layout.initialMembers(4);
	ASSERT_EQ(members.size(), 4u);
	EXPECT_EQ(members[0].slot, 2);
	EXPECT_EQ(members[1].slot, 0);
	EXPECT_EQ(members[2].slot, 1);
	EXPECT_EQ(members[3].slot, -1);
	EXPECT_EQ(members[3].payload, 1u);

	std::vector<bool> occupied = { true, false, false };
	EXPECT_EQ(layout.findSlot("Other", occupied), 1);
}

TEST(HordeFormation, SeatsABuildVariantAsTheUnitThatListsIt)
{
	HordeLayout layout;
	layout.addRank(rank("RankNumber:1 UnitType:MordorArcher Position:X:25 Y:0"));
	layout.addRank(rank("RankNumber:2 UnitType:MordorFighter Position:X:0 Y:0"));
	layout.addPayload("MordorFighter", 1);
	layout.addPayload("MordorArcher", 1);
	const auto lists = [](const std::string& born)
	{
		return [born](const std::string& payload)
		{
			return payload == "MordorFighter" && (born == "MordorFighter1" || born == "MordorFighter2");
		};
	};
	EXPECT_EQ(layout.seatType("MordorFighter1", lists("MordorFighter1")), "MordorFighter");
	EXPECT_EQ(layout.seatType("MordorArcher", lists("MordorArcher")), "MordorArcher");
	EXPECT_EQ(layout.seatType("Other", lists("Other")), "Other");
	EXPECT_EQ(layout.findSlot(layout.seatType("MordorFighter2", lists("MordorFighter2")), { false, false }), 1);
}

static HordeLayout isengardCombo(const std::vector<std::vector<HordePoint>>& ranks)
{
	HordeLayout layout;
	for (std::size_t number = 0; number < ranks.size(); ++number)
	{
		HordeRankInfo info;
		info.rankNumber = static_cast<int>(number) + 1;
		for (const HordePoint& point : ranks[number])
			info.positions.push_back({ point });
		layout.addRank(info);
	}
	return layout;
}

static HordeLayout withPayload(HordeLayout layout, int count)
{
	layout.addPayload("Member", count);
	return layout;
}

static std::vector<bool> occupiedSlots(std::size_t count, std::initializer_list<std::pair<int, int>> ranges)
{
	std::vector<bool> occupied(count, false);
	for (const auto& range : ranges)
		for (int slot = range.first; slot <= range.second; ++slot)
			occupied[slot] = true;
	return occupied;
}

TEST(HordeFormation, FillsFreeSlotsBelowCapacityWithTheNearestOverflowingMember)
{
	const HordeLayout layout = isengardCombo({
		{ { 50, 0 }, { 50, 20 }, { 50, -20 }, { 50, 40 }, { 50, -40 } },
		{ { 50, -60 }, { 30, -60 }, { 10, -60 }, { -10, -60 }, { -30, -60 } },
		{ { 30, 0 }, { 30, 20 }, { 30, -20 }, { 30, 40 }, { 30, -40 } },
		{ { 10, 0 }, { 10, 20 }, { 10, -20 }, { 10, 40 }, { 10, -40 } },
		{ { -10, 0 }, { -10, 20 }, { -10, -20 }, { -10, 40 }, { -10, -40 } },
		{ { 50, 60 }, { 30, 60 }, { 10, 60 }, { -10, 60 }, { -30, 60 } } });
	const std::vector<std::pair<int, int>> expected = { { 27, 15 }, { 26, 16 }, { 28, 17 }, { 25, 18 }, { 29, 19 } };
	EXPECT_EQ(withPayload(layout, 30).overflowMoves(occupiedSlots(30, { { 0, 14 }, { 25, 29 } }), 20), expected);
}

TEST(HordeFormation, LeavesTheSlotAtCapacityFreeWhenItClosesRanks)
{
	const HordeLayout layout = isengardCombo({
		{ { 50, 0 }, { 50, 20 }, { 50, -20 }, { 50, 40 }, { 50, -40 } },
		{ { 50, -60 }, { 30, -60 }, { 10, -60 }, { -10, -60 } },
		{ { 30, 0 }, { 30, 20 }, { 30, -20 }, { 30, 40 }, { 30, -40 } },
		{ { 10, 0 }, { 10, 20 }, { 10, -20 }, { 10, 40 }, { 10, -40 } },
		{ { -10, 0 }, { -10, 20 } },
		{ { 50, 60 }, { 30, 60 }, { 10, 60 } } });
	const std::vector<std::pair<int, int>> expected = { { 23, 17 }, { 22, 18 }, { 21, 19 } };
	EXPECT_EQ(withPayload(layout, 24).overflowMoves(occupiedSlots(24, { { 0, 16 }, { 21, 23 } }), 20), expected);
	EXPECT_TRUE(withPayload(layout, 24).overflowMoves(occupiedSlots(24, { { 0, 16 } }), 20).empty());
	EXPECT_TRUE(withPayload(layout, 24).overflowMoves(occupiedSlots(24, { { 0, 23 } }), 24).empty());
	EXPECT_TRUE(withPayload(layout, 20).overflowMoves(occupiedSlots(24, { { 0, 16 }, { 21, 23 } }), 20).empty());
}

TEST(HordeFormation, ReformsAMovedMemberOnItsOwnUnitType)
{
	const HordeLayout layout = [] {
		HordeLayout result;
		result.addRank(rank("RankNumber:1 UnitType:Fighter Position:X:10 Y:0 Position:X:10 Y:20"));
		result.addRank(rank("RankNumber:2 UnitType:Archer Position:X:0 Y:0 Position:X:0 Y:20"));
		return result;
	}();
	const std::vector<int> current = { 0, 2 };
	const std::vector<HordePoint> positions = { { 10, 0 }, { 10, 20 } };
	EXPECT_GE(layout.farthestFirstSlots(current, positions)[1], 2);
	EXPECT_EQ(layout.farthestFirstSlots(current, positions, {}, {}, { "Fighter", "Fighter" })[1], 1);
}

TEST(HordeFormation, ReplacesMissingUnitTypeAfterOverfilledRanksClose)
{
	const auto knownType = [](const std::string&) { return true; };
	HordeLayout layout;
	const auto addTypedRank = [&](int number, const char* type, int count) {
		HordeRankInfo info;
		info.rankNumber = number;
		info.unitType = type;
		for (int i = 0; i < count; ++i)
			info.positions.push_back({ { static_cast<float>(number * 10), static_cast<float>(i * 10) } });
		layout.addRank(info);
	};
	addTypedRank(1, "Pike", 5);
	addTypedRank(2, "Pike", 5);
	addTypedRank(3, "Bow", 5);
	addTypedRank(4, "Bow", 5);
	addTypedRank(5, "Bow", 5);
	addTypedRank(6, "Pike", 5);
	layout.addPayload("Pike", 15);
	layout.addPayload("Bow", 15);

	std::vector<bool> occupied(30, false);
	for (const HordeMemberSlot& entry : layout.initialMembers(20))
		occupied[entry.slot] = true;
	for (const auto& [from, to] : layout.overflowMoves(occupied, 20))
	{
		occupied[from] = false;
		occupied[to] = true;
	}

	std::vector<bool> bowLost = occupied;
	bowLost[12] = false;
	std::vector<std::string> fifteenPikesFourBows(15, "Pike");
	fifteenPikesFourBows.insert(fifteenPikesFourBows.end(), 4, "Bow");
	const HordeMemberSlot bowReplacement = layout.nextReplacement(20, bowLost, fifteenPikesFourBows, knownType);
	EXPECT_EQ(bowReplacement.payload, 1u);
	EXPECT_EQ(bowReplacement.slot, 12);

	std::vector<bool> pikeLost = occupied;
	pikeLost[18] = false;
	std::vector<std::string> fourteenPikesFiveBows(14, "Pike");
	fourteenPikesFiveBows.insert(fourteenPikesFiveBows.end(), 5, "Bow");
	const HordeMemberSlot pikeReplacement = layout.nextReplacement(20, pikeLost, fourteenPikesFiveBows, knownType);
	EXPECT_EQ(pikeReplacement.payload, 0u);
	EXPECT_EQ(pikeReplacement.slot, 25);

	HordeLayout normal;
	normal.addRank(rank("RankNumber:1 UnitType:Pike Position:X:10 Y:0 Position:X:10 Y:10"));
	normal.addRank(rank("RankNumber:2 UnitType:Bow Position:X:0 Y:0 Position:X:0 Y:10"));
	normal.addPayload("Pike", 2);
	normal.addPayload("Bow", 2);
	const HordeMemberSlot firstMissing = normal.nextReplacement(4, { true, false, false, true }, { "Pike", "Bow" }, knownType);
	EXPECT_EQ(firstMissing.payload, 0u);
	EXPECT_EQ(firstMissing.slot, 1);
	const HordeMemberSlot secondMissing = normal.nextReplacement(4, { true, true, false, true }, { "Pike", "Pike", "Bow" }, knownType);
	EXPECT_EQ(secondMissing.payload, 1u);
	EXPECT_EQ(secondMissing.slot, 2);
}

TEST(HordeFormation, ReplacementSkipsUnknownBirthTypesWithoutMovingLaterSeats)
{
	HordeLayout layout;
	layout.addRank(rank("RankNumber:1 UnitType:Unknown Position:X:10 Y:0"));
	layout.addRank(rank("RankNumber:2 UnitType:Bow Position:X:0 Y:0 Position:X:0 Y:10"));
	layout.addPayload("Unknown", 1);
	layout.addPayload("Bow", 2);
	const auto knownType = [](const std::string& name) { return name == "Bow"; };
	for (int capacity : { 3, 2 })
	{
		const auto replacement = layout.nextReplacement(capacity, { false, false, false }, {}, knownType);
		EXPECT_EQ(replacement.payload, 1u);
		EXPECT_EQ(replacement.slot, 1);
	}
	EXPECT_EQ(layout.nextReplacement(3, { false, true, true }, { "Bow", "Bow" }, knownType).slot, -1);
	EXPECT_EQ(layout.nextReplacement(2, { false, true, false }, { "Bow" }, knownType).slot, -1);
}

TEST(HordeFormation, CapacityLimitsTheInitialMembers)
{
	HordeLayout layout;
	layout.addRank(rank("RankNumber:1 UnitType:A Position:X:0 Y:0 Position:X:0 Y:10 Position:X:0 Y:20"));
	layout.addPayload("A", 15);
	EXPECT_EQ(layout.initialMembers(2).size(), 2u);
	EXPECT_TRUE(layout.initialMembers(layout.capacity()).empty());
	EXPECT_TRUE(layout.initialMembers(-1).empty());
}

TEST(HordeFormation, RotatesOffsetsIntoTheHordeFrame)
{
	const HordePoint same = HordeLayout::rotate({ 50.0f, 20.0f }, 1.0f, 0.0f);
	EXPECT_FLOAT_EQ(same.x, 50.0f);
	EXPECT_FLOAT_EQ(same.y, 20.0f);
	const HordePoint quarter = HordeLayout::rotate({ 50.0f, 20.0f }, 0.0f, 1.0f);
	EXPECT_FLOAT_EQ(quarter.x, -20.0f);
	EXPECT_FLOAT_EQ(quarter.y, 50.0f);
	const HordePoint half = HordeLayout::rotate({ 50.0f, 20.0f }, -1.0f, 0.0f);
	EXPECT_FLOAT_EQ(half.x, -50.0f);
	EXPECT_FLOAT_EQ(half.y, -20.0f);
}

TEST(HordeFormation, LeaderReferencesUseAuthoredRankAndIndex)
{
	HordeLayout layout;
	HordeRankInfo rear;
	rear.rankNumber = 2;
	rear.positions = {{{-10.0f, 3.0f}, true, 1, 1}, {{-10.0f, 0.0f}, true, 1, 9}};
	layout.addRank(rear);
	HordeRankInfo front;
	front.rankNumber = 1;
	front.positions = {{{0.0f, 0.0f}}, {{0.0f, 3.0f}}};
	layout.addRank(front);

	EXPECT_EQ(layout.leaderSlot(2), 1);
	EXPECT_EQ(layout.leaderSlot(3), -1);
	EXPECT_EQ(layout.leaderSlot(0), -1);
	EXPECT_EQ(layout.leaderSlot(-1), -1);
}

TEST(HordeFormation, AmoebaReachIncludesBothRadiiAndOneCell)
{
	EXPECT_TRUE(HordeLayout::withinAmoebaReach(72.0f * 72.0f, 9.5f, 44.72136f, 8.0f, 10.0f));
	EXPECT_FALSE(HordeLayout::withinAmoebaReach(72.5f * 72.5f, 9.5f, 44.72136f, 8.0f, 10.0f));
	EXPECT_FALSE(HordeLayout::withinAmoebaReach(72.0f * 72.0f, 9.0f, 44.72136f, 8.0f, 10.0f));
	EXPECT_TRUE(HordeLayout::withinAmoebaReach(35.0f * 35.0f, 9.0f, 8.0f, 8.0f, 10.0f));
}

TEST(HordeFormation, RangedHordeApproachesToItsOwnWeaponRange)
{
	EXPECT_FLOAT_EQ(HordeLayout::approachRange(262.5f, true, 367.5f, 8.0f), 262.5f);
	EXPECT_FLOAT_EQ(HordeLayout::approachRange(0.0f, false, 12.0f, 25.0f), 25.0f);
	EXPECT_FLOAT_EQ(HordeLayout::approachRange(0.0f, false, 36.0f, 8.0f), 36.0f);
	EXPECT_NEAR(HordeLayout::meleeReleaseRange(44.72f, 8.0f, 9.5f, 10.0f), 72.22f, 1e-3f);
	EXPECT_NEAR(HordeLayout::meleeReleaseRange(54.083269f, 8.0f, 33.5f, 10.0f), 105.583269f, 1e-3f);
	EXPECT_TRUE(HordeLayout::withinMeleeReleaseRange(71.77f * 71.77f, 44.72f, 8.0f, 9.5f, 10.0f));
	EXPECT_FALSE(HordeLayout::withinMeleeReleaseRange(72.42f * 72.42f, 44.72f, 8.0f, 9.5f, 10.0f));
	EXPECT_FALSE(HordeLayout::withinMeleeReleaseRange(77.5f * 77.5f, 50.0f, 8.0f, 9.5f, 10.0f));
	EXPECT_TRUE(HordeLayout::withinMeleeReleaseRange(75.0f * 75.0f, 50.0f, 8.0f, 9.5f, 10.0f));
	EXPECT_TRUE(HordeLayout::withinMeleeReleaseRange(75.0f * 75.0f, 50.0f, 10.0f, 12.0f, 10.0f));
	EXPECT_TRUE(HordeLayout::withinMeleeReleaseRange(75.0f * 75.0f, 50.99f, 8.0f, 12.0f, 10.0f));
	EXPECT_FLOAT_EQ(HordeLayout::scaledRange(12.0f, 1.0f, 1.0f), 12.0f);
	EXPECT_NEAR(HordeLayout::scaledRange(12.0f, 1.2f, 1.0f), 14.4f, 1e-4f);
	EXPECT_NEAR(HordeLayout::scaledRange(12.0f, 1.0f, 0.5f), 6.0f, 1e-4f);
	EXPECT_TRUE(HordeLayout::withinMeleeReleaseRange(75.0f * 75.0f, 50.0f, 8.0f,
		HordeLayout::scaledRange(12.0f, 1.0f, 1.2f), 10.0f));
}

TEST(HordeFormation, StandOffPointLiesOnTheLineToTheTarget)
{
	const HordePoint point = HordeLayout::standOffPoint({600.0f, 0.0f}, {0.0f, 0.0f}, 300.0f, 600.0f);
	EXPECT_FLOAT_EQ(point.x, 300.0f);
	EXPECT_FLOAT_EQ(point.y, 0.0f);
	EXPECT_FLOAT_EQ(HordeLayout::standOffPoint({600.0f, 0.0f}, {400.0f, 0.0f}, 300.0f, 200.0f).x, 400.0f);
}

TEST(HordeFormation, OrderedBowApproachChoosesTheOutermostCellInsideReach)
{
	const auto gap = [](float range, float major, float radius, float direction) {
		const HordePoint target{1900.f, 1300.f};
		const HordePoint from{1900.f + direction * 400.f, 1300.f};
		const auto point = HordeBowBox{major, 50, range + radius}.destination(target, from, 10.f);
		EXPECT_FLOAT_EQ(point.y, target.y);
		return direction * (point.x - target.x);
	};
	for (float direction : {-1.f, 1.f})
	{
		EXPECT_FLOAT_EQ(275.f, gap(250.f, 20.f, 8.f, direction));
		EXPECT_FLOAT_EQ(285.f, gap(250.f, 30.f, 8.f, direction));
		EXPECT_FLOAT_EQ(295.f, gap(250.f, 40.f, 8.f, direction));
		EXPECT_FLOAT_EQ(295.f, gap(260.f, 30.f, 8.f, direction));
		EXPECT_FLOAT_EQ(235.f, gap(200.f, 30.f, 8.f, direction));
		EXPECT_FLOAT_EQ(265.f, gap(220.f, 40.f, 8.f, direction));
		EXPECT_FLOAT_EQ(285.f, gap(250.f, 30.f, 5.f, direction));
		EXPECT_FLOAT_EQ(275.f, gap(250.f, 30.f, 4.9f, direction));
	}
}

TEST(HordeFormation, OrderedBowApproachPreservesNearbyAndUnorderedPositions)
{
	EXPECT_TRUE(HordeLayout::useOrderedBowReach(true, true, true));
	EXPECT_FALSE(HordeLayout::useOrderedBowReach(false, true, true));
	EXPECT_FALSE(HordeLayout::useOrderedBowReach(true, false, true));
	EXPECT_FALSE(HordeLayout::useOrderedBowReach(true, true, false));
	const float reach = HordeLayout::bowReach(250, 30, 8);
	EXPECT_FLOAT_EQ(288.f, reach);
	const auto point = HordeBowBox{30, 50, 258}.destination({1900, 1300}, {1612, 1300}, 10);
	EXPECT_FLOAT_EQ(1612.f, point.x);
	EXPECT_FLOAT_EQ(1300.f, point.y);
}

TEST(HordeFormation, BowApproachUsesAReachableCellOnBothDiagonalHeadings)
{
	for (float sign : {-1.f, 1.f})
	{
		const HordePoint target{1000.f + sign * 346.41016f, 1000.f + sign * 200.f};
		const auto point = HordeBowBox{30, 50, 258}.destination(target, {1000, 1000}, 10.f);
		EXPECT_FLOAT_EQ(105.f, sign * (point.x - 1000.f));
		EXPECT_FLOAT_EQ(55.f, sign * (point.y - 1000.f));
	}
}

TEST(HordeFormation, BowOrderCapturesMovementStartAndKeepsTheLegUntilArrival)
{
	HordeBowOrder order;
	order.accept(false, 10, 21, 1900, 1300);
	EXPECT_TRUE(order.eligible);
	order.accept(true, 20, 21, 1900, 1300);
	EXPECT_FALSE(order.eligible);
	order.accept(true, 21, 21, 1900, 1300);
	struct Snapshot
	{
		std::stringstream data;
		bool loading = false;
		void xferUnsignedInt(unsigned* value) { if (loading) data >> *value; else data << *value << ' '; }
		void xferReal(float* value) { if (loading) data >> *value; else data << *value << ' '; }
		void xferBool(bool* value) { if (loading) data >> *value; else data << *value << ' '; }
	} snapshot;
	order.xfer(&snapshot);
	HordeBowOrder restored;
	snapshot.loading = true;
	restored.xfer(&snapshot);
	EXPECT_TRUE(restored.eligible);
	EXPECT_EQ(21u, restored.requestFrame);
	EXPECT_FLOAT_EQ(1900, restored.x);
	EXPECT_FLOAT_EQ(1300, restored.y);
	EXPECT_TRUE(restored.keepLeg(true, true));
	EXPECT_FALSE(restored.keepLeg(true, false));
	EXPECT_FALSE(restored.keepLeg(false, true));
}

TEST(HordeFormation, BowWalkRechecksDriftFromTheLastRequestEveryFiveFrames)
{
	HordeBowOrder order;
	order.accept(true, 21, 21, 500, 0);
	EXPECT_FALSE(order.shouldRepath(25, 30, 0, 455, 0));
	EXPECT_TRUE(order.shouldRepath(26, 30, 0, 455, 0));
	order.request(26, 455, 0);
	EXPECT_FALSE(order.shouldRepath(31, 90, 0, 440, 0));
	EXPECT_FALSE(order.shouldRepath(36, 180, 0, 430, 0));
	EXPECT_TRUE(order.shouldRepath(41, 200, 0, 430, 0));
	order.accept(false, 0, 21, 500, 0);
	EXPECT_FALSE(order.shouldRepath(41, 180, 0, 535, 0));
	EXPECT_TRUE(order.shouldRepath(46, 210, 0, 535, 0));
}

TEST(HordeFormation, BowArrivalChecksTheTurnedBoxAgainstTheLiveTarget)
{
	const HordeBowBox box{30, 50, 258};
	for (float sign : {-1.f, 1.f})
	{
		const HordePoint forward{0.8660254f * sign, 0.5f * sign};
		const auto inside = [&](float u, float v) {
			return box.contains({u * forward.x - v * forward.y, u * forward.y + v * forward.x}, forward);
		};
		EXPECT_TRUE(inside(285, 0));
		EXPECT_FALSE(inside(300, 0));
		EXPECT_TRUE(inside(285, 80));
		EXPECT_FALSE(inside(285, 100));
	}
	EXPECT_TRUE((HordeBowBox{30, 50, 267.6f}.contains({297, 0}, {1, 0})));
	EXPECT_TRUE((HordeBowBox{30, 50, 323.6656f}.contains({353, 0}, {1, 0})));
}

TEST(HordeFormation, BowAttackMoveHoldsNoTargetOutsideItsBox)
{
	const HordeBowBox box{30, 50, 258};
	HordeAttackMoveSearch<int> search(330.0f);
	int outside = 1;
	if (HordeLayout::attackMoveTakes(true, box.contains({296, 0}, {1, 0})))
		search.consider(&outside, 296.0f * 296.0f);
	EXPECT_EQ(search.target, nullptr);
	EXPECT_TRUE(RouteMapView::asksAgainAfterShortWay(true, true, search.target != nullptr));
}

TEST(HordeFormation, BowAttackMoveLooksPastTheNearestUnitForOneItsBoxReaches)
{
	const HordeBowBox box{30, 50, 258};
	HordeAttackMoveSearch<int> search(330.0f);
	int ahead = 1, aside = 2;
	if (HordeLayout::attackMoveTakes(true, box.contains({295, 0}, {1, 0})))
		search.consider(&ahead, 295.0f * 295.0f);
	if (HordeLayout::attackMoveTakes(true, box.contains({0, 300}, {1, 0})))
		search.consider(&aside, 300.0f * 300.0f);
	EXPECT_EQ(search.target, &aside);
}

TEST(HordeFormation, BowAttackMoveOrderStopsTheIdleScan)
{
	EXPECT_FALSE(HordeLayout::idleScanRuns(true, true));
	EXPECT_TRUE(HordeLayout::idleScanRuns(false, true));
	EXPECT_TRUE(HordeLayout::idleScanRuns(true, false));
}

TEST(HordeFormation, BowAttackMoveAcceptsAnInternalAttackOnlyInsideTheBox)
{
	const HordeBowBox box{30, 50, 258};
	EXPECT_FALSE(HordeLayout::acceptsInternalAttack(true, true, true, box.contains({296, 0}, {1, 0})));
	EXPECT_TRUE(HordeLayout::acceptsInternalAttack(true, true, true, box.contains({285, 0}, {1, 0})));
	EXPECT_TRUE(HordeLayout::acceptsInternalAttack(true, true, false, false));
	EXPECT_TRUE(HordeLayout::acceptsInternalAttack(false, true, true, false));
	EXPECT_TRUE(HordeLayout::acceptsInternalAttack(true, false, true, false));
}

TEST(HordeFormation, BowAttackMoveTakesABuildingOrAircraftWithoutTheBox)
{
	EXPECT_TRUE(HordeLayout::attackMoveTakes(false, false));
	EXPECT_TRUE(HordeLayout::attackMoveTakes(true, true));
	EXPECT_FALSE(HordeLayout::attackMoveTakes(true, false));
}

TEST(HordeFormation, BowBoxDoesNotReachBeyondTheHordesVision)
{
	const HordeBowBox box{30, 40, 290};
	EXPECT_TRUE(box.reachesSeen({300, 0}, {1, 0}, 175.0f * 175.0f, 175.0f));
	EXPECT_FALSE(box.reachesSeen({300, 0}, {1, 0}, 176.0f * 176.0f, 175.0f));
	EXPECT_FALSE(box.reachesSeen({321, 0}, {1, 0}, 100.0f * 100.0f, 175.0f));
}

TEST(HordeFormation, AHaltedBowHordeLetsGoOfATargetThatGotAway)
{
	EXPECT_FALSE(HordeAttackRanks::targetGotAway(365.0f * 365.0f, 250.0f));
	EXPECT_TRUE(HordeAttackRanks::targetGotAway(366.0f * 366.0f, 250.0f));
	EXPECT_FALSE(HordeAttackRanks::targetGotAway(415.0f * 415.0f, 300.0f));
}

TEST(HordeFormation, ACavalryBowHordeHaltsAtItsBoxOnlyForAHumanOwner)
{
	EXPECT_TRUE(HordeAttackRanks::haltsAtBox(true, true));
	EXPECT_FALSE(HordeAttackRanks::haltsAtBox(true, false));
	EXPECT_TRUE(HordeAttackRanks::haltsAtBox(false, true));
	EXPECT_TRUE(HordeAttackRanks::haltsAtBox(false, false));
}

TEST(HordeFormation, ChargeAimsPastTheTarget)
{
	const HordePoint point = HordeLayout::pointBeyond({600.0f, 0.0f}, {0.0f, 0.0f}, 100.0f, 600.0f);
	EXPECT_FLOAT_EQ(point.x, 700.0f);
	EXPECT_FLOAT_EQ(point.y, 0.0f);
	EXPECT_FLOAT_EQ(HordeLayout::distancePast({620.0f, 5.0f}, {600.0f, 0.0f}, {0.0f, 0.0f}, 600.0f), 20.0f);
	EXPECT_FLOAT_EQ(HordeLayout::distancePast({500.0f, 0.0f}, {600.0f, 0.0f}, {0.0f, 0.0f}, 600.0f), -100.0f);
}

TEST(HordeFormation, AttackRankPolicyUsesAuthoredLists)
{
	EXPECT_TRUE(HordeLayout::rankCanAttack(1, {1, 2}, {3}));
	EXPECT_TRUE(HordeLayout::rankCanAttack(3, {1, 2}, {3}));
	EXPECT_FALSE(HordeLayout::rankCanAttack(4, {1, 2}, {3}));
	EXPECT_TRUE(HordeLayout::rankCanAttack(4, {}, {}));
}

TEST(HordeFormation, NearestSlotsKeepMembersInPlaceAfterAnAboutFace)
{
	HordeLayout layout;
	layout.addRank(rank("RankNumber:1 UnitType:Soldier Position:X:50 Y:0 Position:X:50 Y:20"));
	layout.addRank(rank("RankNumber:2 UnitType:Soldier Position:X:30 Y:0 Leader 1 0 Position:X:30 Y:20 Leader 1 1"));
	layout.addRank(rank("RankNumber:3 UnitType:Banner Position:X:10 Y:0"));
	const std::vector<int> current = { 0, 1, 2, 3, 4 };
	const std::vector<HordePoint> mirrored = { { 30.0f, 20.0f }, { 30.0f, 0.0f }, { 50.0f, 20.0f }, { 50.0f, 0.0f }, { 10.0f, 0.0f } };
	const std::vector<int> slots = layout.nearestSlots(current, mirrored, std::sqrt, 3.14159265f);
	ASSERT_EQ(slots.size(), 5u);
	EXPECT_EQ(slots[0], 3);
	EXPECT_EQ(slots[1], 2);
	EXPECT_EQ(slots[2], 1);
	EXPECT_EQ(slots[3], 0);
	EXPECT_EQ(slots[4], 4);
}

TEST(HordeFormation, NearestSlotsKeepUnitTypesAndSkipMembersWithoutSlots)
{
	HordeLayout layout;
	layout.addRank(rank("RankNumber:1 UnitType:Soldier Position:X:0 Y:0 Position:X:0 Y:20"));
	layout.addRank(rank("RankNumber:2 UnitType:Banner Position:X:0 Y:40"));
	const std::vector<int> current = { 0, 2, -1 };
	const std::vector<HordePoint> positions = { { 0.0f, 40.0f }, { 0.0f, 0.0f }, { 0.0f, 20.0f } };
	const std::vector<int> slots = layout.nearestSlots(current, positions, std::sqrt, 3.14159265f);
	ASSERT_EQ(slots.size(), 3u);
	EXPECT_EQ(slots[0], 1);
	EXPECT_EQ(slots[1], 2);
	EXPECT_EQ(slots[2], -1);
}

TEST(HordeFormation, NearestSlotsAvoidCrossingWhenTheBlockShifts)
{
	HordeLayout layout;
	layout.addRank(rank("RankNumber:1 UnitType:Soldier Position:X:50 Y:0"));
	layout.addRank(rank("RankNumber:2 UnitType:Soldier Position:X:30 Y:0"));
	layout.addRank(rank("RankNumber:3 UnitType:Soldier Position:X:10 Y:0"));
	const std::vector<int> current = { 0, 1, 2 };
	const std::vector<HordePoint> behind = { { -38.0f, 0.0f }, { -18.0f, 0.0f }, { 2.0f, 0.0f } };
	const std::vector<int> slots = layout.nearestSlots(current, behind, std::sqrt, 3.14159265f);
	ASSERT_EQ(slots.size(), 3u);
	EXPECT_EQ(slots[0], 2);
	EXPECT_EQ(slots[1], 1);
	EXPECT_EQ(slots[2], 0);
}

TEST(HordeFormation, NearestSlotsKeepCasualtyReservations)
{
	HordeLayout layout;
	layout.addRank(rank("RankNumber:1 UnitType:Soldier Position:X:0 Y:0 Position:X:10 Y:0 Position:X:20 Y:0"));
	const std::vector<int> current = {0, 1};
	const std::vector<HordePoint> positions = {{20.0f, 0.0f}, {0.0f, 0.0f}};
	EXPECT_EQ(layout.nearestSlots(current, positions, std::sqrt, 0.0f, {false, false, true}), (std::vector<int>{1, 0}));
}

TEST(HordeFormation, MemberFollowSpeedCruisesAtHordeSpeedAndCatchesUpWhenLagging)
{
	EXPECT_FLOAT_EQ(HordeLayout::memberFollowSpeed(10.0f, 10.0f, 0.5f), 10.0f);
	EXPECT_FLOAT_EQ(HordeLayout::memberFollowSpeed(10.0f, 14.0f, 0.5f), 12.0f);
	EXPECT_FLOAT_EQ(HordeLayout::memberFollowSpeed(10.0f, -15.0f, 0.5f), 10.0f);
	EXPECT_FLOAT_EQ(HordeLayout::memberFollowSpeed(0.0f, 12.0f, 0.5f), 6.0f);
}

TEST(HordeFormation, FootFormationStepSelectsHoldThenPreviousSlotWhileMoving)
{
	EXPECT_EQ(HordeLayout::footFormationStep(true, true, true), HordeLayout::FootFormationStep::CurrentSlot);
	EXPECT_EQ(HordeLayout::footFormationStep(true, false, false), HordeLayout::FootFormationStep::CurrentSlot);
	EXPECT_EQ(HordeLayout::footFormationStep(false, false, false), HordeLayout::FootFormationStep::CurrentSlot);
	EXPECT_EQ(HordeLayout::footFormationStep(false, true, false), HordeLayout::FootFormationStep::HoldStart);
	EXPECT_EQ(HordeLayout::footFormationStep(false, true, true), HordeLayout::FootFormationStep::PreviousSlot);
}

TEST(HordeFormation, FootDirectSlotStepClampsToOwnMaxSpeed)
{
	EXPECT_FLOAT_EQ(HordeLayout::footDirectSlotStep(25.0f, 11.0f), 11.0f);
	EXPECT_FLOAT_EQ(HordeLayout::footDirectSlotStep(7.36f, 11.0f), 7.36f);
	EXPECT_FLOAT_EQ(HordeLayout::footDirectSlotStep(0.0f, 11.0f), 0.0f);
	EXPECT_FLOAT_EQ(HordeLayout::footDirectSlotStep(-1.0f, 11.0f), 0.0f);
	EXPECT_FLOAT_EQ(HordeLayout::footDirectSlotStep(5.0f, 0.0f), 0.0f);
}

TEST(HordeFormation, FarthestFirstSlotsGivesOutermostMemberFirstPick)
{
	HordeLayout layout;
	layout.addRank(rank("RankNumber:1 UnitType:Soldier Position:X:0 Y:0 Position:X:0 Y:20 Position:X:0 Y:40"));
	const std::vector<int> current = {0, 1, 2};
	const std::vector<HordePoint> positions = {{0.0f, 10.0f}, {0.0f, 20.0f}, {0.0f, 80.0f}};
	EXPECT_EQ(layout.farthestFirstSlots(current, positions), (std::vector<int>{0, 1, 2}));
}

TEST(HordeFormation, FootReformMeasuresTheOffsetOfEachDestination)
{
	HordeLayout layout;
	layout.addRank(rank("RankNumber:1 UnitType:Pike Position:X:0 Y:0 Position:X:0 Y:20"));
	const std::vector<HordePoint> offsets = {{0, 3}, {0, 5}};
	const std::vector<HordePoint> members = {{0, 11}, {0, 25}};
	const auto places = layout.placesAt({}, {1, 0}, {}, offsets);
	EXPECT_EQ(layout.farthestFirstSlots({1, 0}, members, {}, places), (std::vector<int>{0, 1}));
	EXPECT_EQ(layout.farthestFirstSlots({0, 1}, members, {}, places), (std::vector<int>{0, 1}));
}

TEST(HordeFormation, AlternateWithoutRandomOffsetUsesExactPlaces)
{
	std::vector<HordePoint> offsets = {{2.0f, -3.0f}, {-1.0f, 4.0f}};
	int draws = 0;
	auto draw = [&](float extent) { ++draws; return extent * 0.5f; };
	HordeLayout::resetFootOffsets(offsets, HordePoint{}, draw);
	EXPECT_EQ(draws, 0);
	for (const auto& offset : offsets)
	{
		EXPECT_EQ(offset.x, 0.0f);
		EXPECT_EQ(offset.y, 0.0f);
	}
	offsets.resize(1);
	HordeLayout::resetFootOffsets(offsets, HordePoint{4.0f, 0.0f}, draw);
	EXPECT_EQ(draws, 1);
	EXPECT_EQ(offsets.front().x, 2.0f);
	EXPECT_EQ(offsets.front().y, 0.0f);
}

TEST(HordeFormation, NamedBannerOutsideTheRanksKeepsItsOwnPlace)
{
	HordeLayout layout;
	layout.addRank(rank("RankNumber:1 UnitType:GreyCompanySpearmen Position:X:0 Y:12 Position:X:0 Y:-12 Position:X:0 Y:-36 Position:X:0 Y:36 Position:X:0 Y:-60 Position:X:0 Y:60"));
	layout.addRank(rank("RankNumber:2 UnitType:GreyCompanySpearmen Position:X:20 Y:12 Position:X:20 Y:-12 Position:X:20 Y:-36 Position:X:20 Y:36 Position:X:20 Y:-60 Position:X:20 Y:60"));
	HordeBannerCarrierPosition banner;
	ASSERT_TRUE(HordeAttributes::parseBannerCarrierPosition(tokens("UnitType:HostOfTheWestElrohir Pos:X:40 Y:0"), banner));
	std::vector<int> current;
	std::vector<HordePoint> members;
	for (int i = 0; i < 12; ++i)
	{
		current.push_back(i);
		members.push_back(layout.slots()[i].position);
	}
	current.push_back(-1);
	members.push_back(banner.position);
	const auto places = layout.placesAt({}, {1, 0}, {}, std::vector<HordePoint>(12, {1, 2}));
	EXPECT_EQ(layout.farthestFirstSlots(current, members, {}, places), current);
}

TEST(HordeFormation, FarthestFirstSlotsRespectsUnitTypesAndCasualtyReservations)
{
	HordeLayout layout;
	layout.addRank(rank("RankNumber:1 UnitType:Pike Position:X:10 Y:0 Position:X:10 Y:20"));
	layout.addRank(rank("RankNumber:2 UnitType:Bow Position:X:-10 Y:0 Position:X:-10 Y:20"));
	const std::vector<int> current = {0, 2};
	const std::vector<HordePoint> positions = {{-10.0f, 20.0f}, {10.0f, 0.0f}};
	EXPECT_EQ(layout.farthestFirstSlots(current, positions, {false, true, false, false}), (std::vector<int>{0, 2}));
}

TEST(HordeFormation, FarthestFirstSlotsKeepsUniformDistancesOnNinetyDegreeTurn)
{
	HordeLayout layout;
	layout.addRank(rank("RankNumber:1 UnitType:Archer Position:X:7.3 Y:0 Position:X:7.3 Y:20 Position:X:7.3 Y:-20 Position:X:7.3 Y:40 Position:X:7.3 Y:-40"));
	layout.addRank(rank("RankNumber:2 UnitType:Archer Position:X:-12.7 Y:0 Position:X:-12.7 Y:20 Position:X:-12.7 Y:-20 Position:X:-12.7 Y:40 Position:X:-12.7 Y:-40"));
	std::vector<int> current;
	std::vector<HordePoint> rotated;
	for (int i = 0; i < 10; ++i)
	{
		current.push_back(i);
		const HordePoint p = layout.slots()[i].position;
		rotated.push_back(HordePoint{p.y, -p.x});
	}
	const std::vector<int> assigned = layout.farthestFirstSlots(current, rotated);
	float maxDistSq = 0.0f;
	for (std::size_t i = 0; i < assigned.size(); ++i)
	{
		ASSERT_GE(assigned[i], 0);
		const HordePoint& dst = layout.slots()[assigned[i]].position;
		const float dx = rotated[i].x - dst.x;
		const float dy = rotated[i].y - dst.y;
		maxDistSq = std::max(maxDistSq, dx * dx + dy * dy);
	}
	EXPECT_LE(maxDistSq, 36.0f * 36.0f);
}

static HordeLayout minerBlock()
{
	HordeLayout layout;
	layout.addRank(rank("RankNumber:1 UnitType:Miner Position:X:17.5 Y:0 Position:X:17.5 Y:20 Position:X:17.5 Y:-20 Position:X:17.5 Y:40 Position:X:17.5 Y:-40"));
	layout.addRank(rank("RankNumber:2 UnitType:Miner Position:X:-2.5 Y:0 Position:X:-2.5 Y:20 Position:X:-2.5 Y:-20 Position:X:-2.5 Y:40 Position:X:-2.5 Y:-40"));
	layout.addRank(rank("RankNumber:3 UnitType:Miner Position:X:-22.5 Y:0 Position:X:-22.5 Y:20 Position:X:-22.5 Y:-20 Position:X:-22.5 Y:40 Position:X:-22.5 Y:-40"));
	return layout;
}

TEST(HordeFormation, FarthestFirstSlotsBreaksSymmetricGridTiesWithSwapPopAndReleasedOrder)
{
	const HordeLayout layout = minerBlock();
	std::vector<int> current;
	std::vector<HordePoint> rotated;
	for (int i = 0; i < 15; ++i)
	{
		current.push_back(i);
		const HordePoint p = layout.slots()[i].position;
		rotated.push_back(HordePoint{p.y, -p.x});
	}
	const std::vector<int> expected = {9, 4, 14, 2, 12, 7, 5, 13, 0, 10, 8, 3, 6, 1, 11};
	EXPECT_EQ(layout.farthestFirstSlots(current, rotated), expected);
}

static std::vector<int> minerTurnSlots(const HordePoint* before = nullptr)
{
	const HordeLayout layout = minerBlock();
	const HordePoint after{435.0f, 1105.0f + 10.0f / 3.0f};
	std::vector<int> current;
	std::vector<HordePoint> positions;
	for (int i = 0; i < 15; ++i)
	{
		current.push_back(i);
		const HordePoint p = layout.slots()[i].position;
		const HordePoint member{435.0f + p.x, 1105.0f + p.y};
		const HordePoint offset = HordeLayout::reformOffset(member, after, before);
		positions.push_back(HordeLayout::rotate(offset, 0.0f, -1.0f));
	}
	return layout.farthestFirstSlots(current, positions);
}

TEST(HordeFormation, FootRanksFinishTheLastStepAfterBothQuarterTurns)
{
	const bool direct = HordeLayout::directFootArrival(false, false, true, false, false);
	EXPECT_TRUE(direct);
	for (const HordePoint offset : {HordePoint{0.0f, 1.71f}, HordePoint{-1.71f, 0.0f}})
	{
		const float error = std::hypot(offset.x, offset.y);
		ASSERT_GT(error, HordeLayout::slotWakeDistance(direct));
		ASSERT_GE(error, HordeLayout::slotArrivalDistance(direct));
		EXPECT_FLOAT_EQ(error - HordeLayout::footDirectSlotStep(error, 11.0f), 0.0f);
	}
	EXPECT_FLOAT_EQ(HordeLayout::slotWakeDistance(direct), 0.0f);
	EXPECT_FLOAT_EQ(HordeLayout::slotArrivalDistance(direct), 0.0f);
}

TEST(HordeFormation, PlainFootDestinationClosesSmallGapsAfterWalkingAndTurning)
{
	const bool direct = HordeLayout::directFootArrival(false, false, true, false, false);
	for (float distance : {0.0015f, 0.0044f, 0.09f, 9.0f})
	{
		EXPECT_GT(distance, HordeLayout::slotWakeDistance(direct));
		EXPECT_GE(distance, HordeLayout::slotArrivalDistance(direct));
		EXPECT_EQ(HordeLayout::footDirectSlotStep(distance, 9.0f), distance);
	}
}

static std::vector<int> quarterTurnFromRest(const std::vector<HordePoint>& slots, HordePoint center, HordePoint anchor)
{
	HordeLayout layout;
	HordeRankInfo rankInfo;
	rankInfo.unitType = "Soldier";
	std::vector<int> current;
	std::vector<HordePoint> positions;
	for (const auto& slot : slots)
	{
		current.push_back(static_cast<int>(current.size()));
		rankInfo.positions.push_back({slot});
		const float x = anchor.x - (slot.y - center.y);
		const float y = anchor.y + (slot.x - center.x);
		float start = x + 0.0015f;
		if (start - x > HordeLayout::slotWakeDistance(true))
			start -= HordeLayout::footDirectSlotStep(start - x, 9.0f);
		EXPECT_EQ(start, x);
		positions.push_back({anchor.x - start + center.x, anchor.y - y + center.y});
	}
	layout.addRank(rankInfo);
	return layout.farthestFirstSlots(current, positions);
}

TEST(HordeFormation, FinalFootStepBypassesVelocityFloorAndDoesNotRestartGait)
{
	for (float distance : {0.00001f, 0.0001220703125f, 0.09f, 5.0f})
	{
		float step = HordeLayout::footDirectSlotStep(distance, 5.0f);
		ASSERT_TRUE(HordeLayout::placeFootOnSlot(true, distance, step));
		EXPECT_EQ(HordeLayout::quietFootCorrection(true, distance), distance < 0.1f);
		EXPECT_FALSE(HordeLayout::placeFootOnSlot(false, distance, step));
		EXPECT_FALSE(HordeLayout::quietFootCorrection(false, distance));
	}
	EXPECT_FALSE(HordeLayout::placeFootOnSlot(true, 5.1f, 5.0f));
	EXPECT_FALSE(HordeLayout::placeFootOnSlot(true, 0.0f, 0.0f));
}

TEST(HordeFormation, TowerGuardQuarterTurnFromRest)
{
	const std::vector<HordePoint> slots{{30,-40},{50,-40},{10,-40},{50,-20},{10,-20},
		{30,-20},{30,0},{10,40},{50,0},{10,0},{30,40},{50,40},{30,20},{50,20},{10,20}};
	EXPECT_EQ(quarterTurnFromRest(slots, {32.5f, 0}, {2835, 1304.9999f}),
		(std::vector<int>{9, 4, 14, 2, 7, 12, 5, 13, 0, 10, 8, 3, 6, 1, 11}));
}

TEST(HordeFormation, FootArrivalLeavesRidersBannersAndContactAlone)
{
	for (bool direct : {HordeLayout::directFootArrival(true, false, true, false, false),
		HordeLayout::directFootArrival(false, true, true, false, false),
		HordeLayout::directFootArrival(false, false, true, true, false),
		HordeLayout::directFootArrival(false, false, false, false, false),
		HordeLayout::directFootArrival(false, false, true, false, true)})
	{
		EXPECT_FALSE(direct);
		EXPECT_FLOAT_EQ(HordeLayout::slotWakeDistance(direct), 1.0f);
		EXPECT_FLOAT_EQ(HordeLayout::slotArrivalDistance(direct), 2.0f);
	}
}

TEST(HordeFormation, CardinalFootReformPreservesQuarterTurnTies)
{
	const float quarter = 1.57079632679489661923f;
	const auto axes = HordeLayout::formationAxes(-quarter, std::cos(-quarter), std::sin(-quarter), false);
	EXPECT_EQ(axes.x, 0.0f);
	EXPECT_EQ(axes.y, -1.0f);
	const auto layout = minerBlock();
	std::vector<int> current;
	std::vector<HordePoint> positions;
	for (int i = 0; i < 15; ++i)
	{
		current.push_back(i);
		positions.push_back(HordeLayout::rotate(layout.slots()[i].position, axes.x, axes.y));
	}
	EXPECT_EQ(layout.farthestFirstSlots(current, positions), (std::vector<int>{9, 4, 14, 2, 12, 7, 5, 13, 0, 10, 8, 3, 6, 1, 11}));
	for (float angle : {quarter, -quarter, 2.0f * quarter, -2.0f * quarter})
	{
		const auto foot = HordeLayout::formationAxes(angle, std::cos(angle), std::sin(angle), false);
		EXPECT_EQ(foot.x, std::round(std::cos(angle)));
		EXPECT_EQ(foot.y, std::round(std::sin(angle)));
		const auto horse = HordeLayout::formationAxes(angle, std::cos(angle), std::sin(angle), true);
		EXPECT_EQ(horse.x, std::cos(angle));
		EXPECT_EQ(horse.y, std::sin(angle));
	}
}

TEST(HordeFormation, AFootHeadingThatDriftedByRoundingCountsAsStraight)
{
	const float quarter = 1.57079632679489661923f;
	const auto axes = [](float angle) { return HordeLayout::formationAxes(angle, std::cos(angle), std::sin(angle), false); };
	for (const float straight : {-2.0f * quarter, -quarter, 0.0f, quarter, 2.0f * quarter})
	{
		for (const float drift : {-6.7e-7f, 6.7e-7f})
		{
			EXPECT_EQ(axes(straight + drift).x, std::round(std::cos(straight))) << straight;
			EXPECT_EQ(axes(straight + drift).y, std::round(std::sin(straight))) << straight;
		}
		const float slanted = straight + 1e-4f;
		EXPECT_EQ(axes(slanted).x, std::cos(slanted));
		EXPECT_EQ(axes(slanted).y, std::sin(slanted));
	}
}

TEST(HordeFormation, ADoubleHordeTurnsWestTheWayItWasRecorded)
{
	HordeRankInfo info;
	info.unitType = "Soldier";
	for (const HordePoint place : std::vector<HordePoint>{{50, 0}, {50, 20}, {50, -20}, {50, 40}, {50, -40}, {50, -60},
		{30, -60}, {10, -60}, {-10, -60}, {-30, -60}, {30, 0}, {30, 20}, {30, -20}, {30, 40}, {30, -40},
		{10, 0}, {10, 20}, {10, -20}, {10, 40}, {10, -40}, {-10, 0}, {-10, 20}, {-10, -20}, {-10, 40}, {-10, -40},
		{50, 60}, {30, 60}, {10, 60}, {-10, 60}, {-30, 60}})
		info.positions.push_back({place});
	HordeLayout layout;
	layout.addRank(info);
	const std::vector<HordePoint> men{{495, 3136.6125f}, {495, 3116.6125f}, {495, 3096.6125f}, {475, 3116.6125f},
		{495, 3076.6125f}, {495, 3056.6125f}, {455, 3076.6125f}, {435, 3076.6125f}, {415, 3076.6125f}, {375, 3076.6125f},
		{415, 3096.6125f}, {455, 3096.6125f}, {475, 3096.6125f}, {455, 3116.6125f}, {475, 3076.6125f}, {395, 3096.6125f},
		{395, 3116.6125f}, {395, 3076.6125f}, {435, 3116.6125f}, {435, 3096.6125f}, {375, 3116.6125f}, {375, 3136.6125f},
		{375, 3096.6125f}, {415, 3116.6125f}, {375, 3056.6125f}, {475, 3136.6125f}, {455, 3136.6125f}, {435, 3136.6125f},
		{415, 3136.6125f}, {395, 3136.6125f}};
	const std::vector<int> before{5, 6, 7, 14, 8, 9, 22, 20, 21, 28, 16, 17, 19, 12, 24, 18, 13, 23, 10, 15, 26, 25, 27, 11, 29,
		4, 2, 0, 1, 3};
	const std::vector<int> recorded{9, 22, 20, 24, 21, 25, 28, 27, 26, 1, 16, 17, 15, 7, 29, 10, 12, 11, 6, 23, 2, 4, 0, 13, 3,
		8, 5, 18, 19, 14};
	const float heading = 3.14159265f - 6.7e-7f;
	const auto axes = HordeLayout::formationAxes(heading, std::cos(heading), std::sin(heading), false);
	const auto places = layout.placesAt({435.0f, 3104.9998f}, axes, {570.0f / 31.0f, 0.0f}, {});
	EXPECT_EQ(layout.farthestFirstSlots(before, men, {}, places), recorded);
}

TEST(HordeFormation, AMixedHordeTurnsNorthTheWayItWasRecorded)
{
	const auto ranked = [](const char* type, std::vector<HordePoint> places) {
		HordeRankInfo info;
		info.unitType = type;
		for (const HordePoint place : places)
			info.positions.push_back({place});
		return info;
	};
	HordeLayout layout;
	layout.addRank(ranked("Guard", {{50, 60}, {50, -60}, {30, -60}, {30, 60}, {10, -60}, {50, 0}, {50, 20}, {50, -20},
		{50, 40}, {50, -40}}));
	layout.addRank(ranked("Archer", {{30, 0}, {30, 20}, {30, -20}, {30, 40}, {30, -40}, {10, 0}, {10, 20}, {10, -20},
		{10, 40}, {10, -40}}));
	std::vector<int> before;
	for (int slot = 0; slot < 20; ++slot)
		before.push_back(slot);
	const HordePoint anchor{2835.0f, 1105.0f};
	const auto men = layout.placesAt(anchor, {1, 0}, {30, 0}, {});
	const auto places = layout.placesAt(anchor, {0, 1}, {30, 0}, {});
	const std::vector<int> recorded{5, 2, 4, 6, 3, 1, 0, 9, 8, 7, 17, 12, 14, 10, 18, 16, 13, 19, 11, 15};
	EXPECT_EQ(layout.farthestFirstSlots(before, men, {}, places), recorded);
}

TEST(HordeFormation, FootReformUsesTheLocomotorTurnLimit)
{
	EXPECT_FALSE(HordeLayout::needsFootReform(false, false, 1.5f, 1.5f));
	EXPECT_TRUE(HordeLayout::needsFootReform(false, false, 1.51f, 1.5f));
	EXPECT_FALSE(HordeLayout::needsFootReform(false, false, 1.51f, 1.6f));
	EXPECT_TRUE(HordeLayout::needsFootReform(true, false, 0.1f, 1.5f));
	EXPECT_FALSE(HordeLayout::needsFootReform(false, true, 1.51f, 1.5f));
}

TEST(HordeFormation, FootTurnRanksMembersBeforeTheAnchorStep)
{
	const HordePoint before{435.0f, 1105.0f};
	const auto slots = minerTurnSlots(&before);
	EXPECT_EQ(slots, (std::vector<int>{9, 4, 14, 2, 12, 7, 5, 13, 0, 10, 8, 3, 6, 1, 11}));
	const auto layout = minerBlock();
	for (int i = 0; i < 15; ++i)
		EXPECT_LE(layout.slots().at(slots.at(i)).position.x - layout.slots()[i].position.y, 20.0f);
}

TEST(HordeFormation, ReformWithoutAnEarlierPositionUsesCurrentAnchor)
{
	EXPECT_EQ(minerTurnSlots(), (std::vector<int>{2, 4, 7, 0, 12, 8, 6, 5, 1, 10, 9, 13, 14, 3, 11}));
}

TEST(HordeFormation, RiderHeadingAlignedRequiresWithinFortyFiveDegrees)
{
	constexpr float degree = 3.14159265358979323846f / 180.0f;
	EXPECT_TRUE(HordeLayout::isRiderHeadingAligned(44.5f * degree));
	EXPECT_TRUE(HordeLayout::isRiderHeadingAligned(45.0f * degree));
	EXPECT_FALSE(HordeLayout::isRiderHeadingAligned(45.5f * degree));
	EXPECT_FALSE(HordeLayout::isRiderHeadingAligned(52.2f * degree));
	EXPECT_TRUE(HordeLayout::isRiderHeadingAligned(0.0f));
	EXPECT_TRUE(HordeLayout::isRiderHeadingAligned(HordeLayout::RIDER_HEADING_ALIGN_TOLERANCE));
	EXPECT_TRUE(HordeLayout::isRiderHeadingAligned(-HordeLayout::RIDER_HEADING_ALIGN_TOLERANCE));
	EXPECT_FALSE(HordeLayout::isRiderHeadingAligned(HordeLayout::RIDER_HEADING_ALIGN_TOLERANCE + 0.01f));
	EXPECT_FALSE(HordeLayout::isRiderHeadingAligned(-HordeLayout::RIDER_HEADING_ALIGN_TOLERANCE - 0.01f));
}

TEST(HordeFormation, SleepingAndAwakeRidersTurnTogetherAfterWake)
{
	using Wake = HordeLayout::RiderWake;
	for (bool held : {false, true})
	{
		const unsigned int wake = HordeLayout::cavalryRiderWakeFrame(43, 1.57f, held);
		EXPECT_EQ(wake, held ? 48u : 43u);
		for (bool awake : {false, true})
		{
			unsigned int firstTurn = 0;
			for (unsigned int frame = 43; frame <= 50; ++frame)
			{
				const auto action = HordeLayout::riderWake(frame, wake);
				if (awake && action == Wake::Steer)
				{
					firstTurn = frame;
					break;
				}
				if (action == Wake::Wake)
					awake = true;
			}
			EXPECT_EQ(firstTurn, held ? 49u : 44u);
		}
	}
}

TEST(HordeFormation, SmallHeadingCorrectionsDoNotScheduleRiders)
{
	EXPECT_EQ(HordeLayout::cavalryRiderWakeFrame(43, 0.017453293f, true), 0u);
	EXPECT_EQ(HordeLayout::cavalryRiderWakeFrame(43, -HordeLayout::RIDER_HEADING_ALIGN_TOLERANCE, false), 0u);
	EXPECT_EQ(HordeLayout::riderWake(43, 0), HordeLayout::RiderWake::Steer);
}

TEST(HordeFormation, AMemberOfAMixedCavalryHordeWalksOnlyWithinHalfATurnStep)
{
	constexpr float DEGREE = 0.017453293f;
	constexpr float SPEARMAN = 120.0f * DEGREE;
	constexpr float RIDER = 45.0f * DEGREE;
	constexpr float STEP = 11.0f;
	EXPECT_TRUE(HordeLayout::walksToNewPlace(0.0f, SPEARMAN, 34.0f, STEP));
	EXPECT_TRUE(HordeLayout::walksToNewPlace(59.0f * DEGREE, SPEARMAN, 34.0f, STEP));
	EXPECT_TRUE(HordeLayout::walksToNewPlace(-59.0f * DEGREE, SPEARMAN, 34.0f, STEP));
	EXPECT_FALSE(HordeLayout::walksToNewPlace(61.0f * DEGREE, SPEARMAN, 34.0f, STEP));
	EXPECT_TRUE(HordeLayout::walksToNewPlace(22.0f * DEGREE, RIDER, 34.0f, STEP));
	EXPECT_FALSE(HordeLayout::walksToNewPlace(26.0f * DEGREE, RIDER, 34.0f, STEP));
}

TEST(HordeFormation, AMemberWalksToHisNewPlaceFromAFifthOfHisTopStepOn)
{
	constexpr float RIDER = 0.7853982f;
	EXPECT_FALSE(HordeLayout::walksToNewPlace(0.0f, RIDER, 1.1f, 11.0f));
	EXPECT_FALSE(HordeLayout::walksToNewPlace(0.0f, RIDER, 2.192f, 11.0f));
	EXPECT_TRUE(HordeLayout::walksToNewPlace(0.0f, RIDER, 2.2f, 11.0f));
	EXPECT_TRUE(HordeLayout::walksToNewPlace(0.0f, RIDER, 2.2085f, 11.0f));
}

TEST(HordeFormation, AMemberWhoMarchesIntoTheTurnNeedsNoOtherWalk)
{
	EXPECT_TRUE(HordeLayout::marchesIntoReform(11.0f, 11.0f));
	EXPECT_FALSE(HordeLayout::marchesIntoReform(0.34f, 11.0f));
	EXPECT_FALSE(HordeLayout::marchesIntoReform(0.92f, 11.0f));
	EXPECT_FALSE(HordeLayout::marchesIntoReform(0.0f, 11.0f));
}

TEST(HordeFormation, ARecordedRiderTurnsByTheShareOfTwentyUnitsLeftToHisNewPlace)
{
	struct Recording { float distance, needed, turned; };
	for (const Recording& recorded : {Recording{2.20f, 16.7f, 1.8f}, {2.65f, 66.3f, 8.8f}, {5.37f, 66.6f, 17.9f},
		{7.05f, 119.5f, 42.1f}, {10.19f, 179.6f, 91.5f}, {25.0f, 168.0f, 168.0f}})
	{
		SCOPED_TRACE(recorded.distance);
		EXPECT_NEAR(recorded.needed * HordeLayout::headingShareOfReformStep(true, recorded.distance), recorded.turned, 0.1f);
		EXPECT_FLOAT_EQ(HordeLayout::headingShareOfReformStep(false, recorded.distance), 1.0f);
	}
}

TEST(HordeFormation, AMixedCavalryReformEndsWhenAllAreAlignedAndHaveWalkedToTheirNewPlaces)
{
	EXPECT_FALSE(HordeLayout::endsCavalryReform(true, true, false));
	EXPECT_TRUE(HordeLayout::endsCavalryReform(true, true, true));
	EXPECT_FALSE(HordeLayout::endsCavalryReform(false, true, true));
	EXPECT_TRUE(HordeLayout::endsCavalryReform(true, false, false));
	EXPECT_FALSE(HordeLayout::endsCavalryReform(false, false, false));
}

TEST(HordeFormation, ShouldHoldCavalryTurnUntilRidersAlign)
{
	EXPECT_TRUE(HordeLayout::shouldHoldCavalryTurn(true, false, true));
	EXPECT_TRUE(HordeLayout::shouldHoldCavalryTurn(false, true, false));
	EXPECT_FALSE(HordeLayout::shouldHoldCavalryTurn(false, true, true));
	EXPECT_FALSE(HordeLayout::shouldHoldCavalryTurn(false, false, false));
}

TEST(HordeFormation, NearestSlotsReverseFlankFilesWithinOneRank)
{
	HordeLayout layout;
	layout.addRank(rank("RankNumber:1 UnitType:Soldier Position:X:20 Y:0 Position:X:20 Y:-20 Position:X:0 Y:-20"));
	layout.addRank(rank("RankNumber:2 UnitType:Soldier Position:X:0 Y:0 Position:X:20 Y:20 Position:X:0 Y:20"));
	const std::vector<HordePoint> mirrored = {{0, 0}, {0, 20}, {20, 20}, {20, 0}, {0, -20}, {20, -20}};
	EXPECT_EQ(layout.nearestSlots({0, 1, 2, 3, 4, 5}, mirrored, std::sqrt, 3.14159265f), (std::vector<int>{3, 5, 4, 0, 2, 1}));
}

TEST(HordeFormation, NearestSlotsSwapFilesToShortenAnIrregularReform)
{
	HordeLayout layout;
	layout.addRank(rank("RankNumber:1 UnitType:Soldier Position:X:0 Y:0 Position:X:40 Y:10"));
	const std::vector<HordePoint> positions = {{39, 0}, {1, 10}};
	EXPECT_EQ(layout.nearestSlots({0, 1}, positions, std::sqrt, 0.0f), (std::vector<int>{0, 1}));
	EXPECT_EQ(layout.nearestSlots({0, 1}, positions, std::sqrt, 1.57079633f), (std::vector<int>{0, 1}));
	EXPECT_EQ(layout.nearestSlots({0, 1}, positions, std::sqrt, 3.14159265f), (std::vector<int>{1, 0}));
}

TEST(HordeFormation, AutonomousEngagementEndsOnTargetChangeOrMovement)
{
	HordeEngagement engagement{7, 10.0f, 20.0f};
	EXPECT_TRUE(engagement.remainsStationary(7, 10.0f, 20.0f));
	EXPECT_FALSE(engagement.remainsStationary(7, 11.0f, 20.0f));
	EXPECT_FALSE(engagement.remainsStationary(7, 10.0f, 20.0f));
	engagement = {7, 10.0f, 20.0f};
	EXPECT_FALSE(engagement.remainsStationary(8, 10.0f, 20.0f));
}

TEST(HordeFormation, MeleeRanksStandWhenTheRangedFinderReaches)
{
	HordeAttackRanks ranks;
	ranks.addWeapon(true);
	EXPECT_TRUE(ranks.engageAtRange(true, true));
	EXPECT_FALSE(ranks.engageAtRange(true, false));
	EXPECT_FALSE(ranks.engageAtRange(false, true));
	ranks.addWeapon(false);
	EXPECT_TRUE(ranks.engageAtRange(true, true));
	EXPECT_FALSE(ranks.engageAtRange(true, false));
	EXPECT_FALSE(ranks.engageAtRange(false, true));
	HordeAttackRanks bows;
	bows.addWeapon(false);
	EXPECT_FALSE(bows.engageAtRange(true, true));
}

TEST(HordeFormation, TheSoldierThatSuppliesTheReachMustItselfBeSeen)
{
	struct Body { bool seen; bool inReach; };
	const auto seen = [](const Body& body) { return body.seen; };
	const auto reaches = [](const Body& body) { return body.inReach; };
	const std::vector<Body> apart{{true, false}, {false, true}};
	EXPECT_FALSE(HordeAttackRanks::bodySupplies(apart, seen, reaches));
	const std::vector<Body> together{{false, true}, {true, true}};
	EXPECT_TRUE(HordeAttackRanks::bodySupplies(together, seen, reaches));
}

TEST(HordeFormation, AComputerOwnedHordeChasesOnAttackMoveUnlessItIsMixed)
{
	HordeAttackRanks bows;
	bows.addWeapon(false);
	EXPECT_TRUE(bows.chasesOnAttackMove(false, true));
	EXPECT_FALSE(bows.chasesOnAttackMove(true, true));
	EXPECT_FALSE(bows.chasesOnAttackMove(false, false));
	HordeAttackRanks swords;
	swords.addWeapon(true);
	EXPECT_TRUE(swords.chasesOnAttackMove(false, false));
	EXPECT_FALSE(swords.chasesOnAttackMove(true, false));
	HordeAttackRanks mixed;
	mixed.addWeapon(true);
	mixed.addWeapon(false);
	EXPECT_FALSE(mixed.chasesOnAttackMove(false, false));
}

TEST(HordeFormation, AFollowingHordeAsksForANewPathAtMostEveryFifthStep)
{
	HordeChase chase;
	EXPECT_TRUE(chase.follows(100));
	EXPECT_FALSE(chase.follows(104));
	EXPECT_TRUE(chase.follows(105));
}

TEST(HordeFormation, AChaseStopsDeadOnTheFifthStepWhenAWalkingTargetIsFiveStepsShort)
{
	HordeChase chase;
	EXPECT_FALSE(chase.halts(7, 20, 500.0f, 0.0f, 90.0f, 10.0f));
	for (unsigned frame = 21; frame < 25; ++frame)
		EXPECT_FALSE(chase.halts(7, frame, 500.0f - static_cast<float>(frame), 0.0f, 30.0f, 10.0f));
	EXPECT_TRUE(chase.halts(7, 25, 475.0f, 0.0f, 30.0f, 10.0f));
}

TEST(HordeFormation, AChaseBetweenBeatsIgnoresTheBoxWhileTheTargetWalks)
{
	HordeChase chase;
	EXPECT_FALSE(chase.halts(7, 20, 500.0f, 0.0f, 90.0f, 10.0f));
	EXPECT_FALSE(chase.halts(7, 22, 490.0f, 0.0f, 0.0f, 10.0f));
	EXPECT_FALSE(chase.halts(7, 25, 480.0f, 0.0f, 51.0f, 10.0f));
	EXPECT_TRUE(chase.halts(7, 30, 470.0f, 0.0f, 50.0f, 10.0f));
}

TEST(HordeFormation, AChaseOfAStandingTargetWalksOnUntilTheBoxReaches)
{
	HordeChase chase;
	for (unsigned frame = 20; frame < 30; ++frame)
		EXPECT_FALSE(chase.halts(7, frame, 500.0f, 0.0f, 30.0f, 10.0f));
	EXPECT_TRUE(chase.halts(7, 30, 500.0f, 0.0f, 0.0f, 10.0f));
}

TEST(HordeFormation, BowBoxShortfallIsTheDistanceTheBoxStillLacks)
{
	const HordeBowBox box{30, 50, 250};
	EXPECT_FLOAT_EQ(box.shortfall({310, 0}, {1, 0}), 30.0f);
	EXPECT_EQ(box.shortfall({280, 0}, {1, 0}), 0.0f);
}

TEST(HordeFormation, MixedVolleyAssignsStructuresOnlyToRangedMembers)
{
	EXPECT_FALSE(HordeAttackRanks::assignTarget(true, true, true));
	EXPECT_TRUE(HordeAttackRanks::assignTarget(true, false, true));
	EXPECT_TRUE(HordeAttackRanks::assignTarget(true, true, false));
	EXPECT_TRUE(HordeAttackRanks::assignTarget(false, true, true));
}

TEST(HordeFormation, BowAttackMoveChoosesNearestCentreDespiteFartherCandidates)
{
	HordeAttackRanks ranks;
	ranks.addWeapon(false);
	HordeAttackMoveSearch<int> search(ranks.attackMoveRadius(250.0f, 50.0f));
	int outside = 1, edge = 2, near = 3;
	search.consider(&outside, 301.0f * 301.0f);
	search.consider(&edge, 300.0f * 300.0f);
	EXPECT_EQ(search.target, &edge);
	search.consider(&near, 280.0f * 280.0f);
	search.consider(&outside, 301.0f * 301.0f);
	EXPECT_EQ(search.target, &near);
}

TEST(HordeFormation, BowAttackMoveTakesTheHighestValueLessEdgeDistance)
{
	int pikemen = 1, archers = 2, infantry = 3, hero = 4;
	const auto take = [](int& first, float firstValue, float firstDistance, int& second, float secondValue,
		float secondDistance)
	{
		HordeAttackMoveSearch<int> search(1000.0f);
		search.considerByValue(&first, firstDistance * firstDistance, firstValue, firstDistance);
		search.considerByValue(&second, secondDistance * secondDistance, secondValue, secondDistance);
		return search.target;
	};
	EXPECT_EQ(take(archers, 500.0f, 200.0f, pikemen, 600.0f, 260.0f), &pikemen);
	EXPECT_EQ(take(infantry, 500.0f, 260.0f, archers, 500.0f, 200.0f), &archers);
	EXPECT_EQ(take(infantry, 500.0f, 200.0f, hero, 700.0f, 280.0f), &hero);
	EXPECT_EQ(take(infantry, 500.0f, 260.0f, archers, 500.0f, 261.0f), &infantry);
}

TEST(HordeFormation, BowAttackMoveValueDoesNotStretchTheRadiusOrPreferABuilding)
{
	int archers = 1, pikemen = 2, tower = 3;
	HordeAttackMoveSearch<int> search(300.0f);
	search.considerByValue(&pikemen, 301.0f * 301.0f, 600.0f, 250.0f);
	EXPECT_EQ(search.target, nullptr);
	search.consider(&tower, 100.0f * 100.0f, true);
	search.considerByValue(&archers, 280.0f * 280.0f, 500.0f, 230.0f);
	EXPECT_EQ(search.target, &archers);
	search.consider(&tower, 50.0f * 50.0f, true);
	EXPECT_EQ(search.target, &archers);
}

TEST(HordeFormation, ArcherTargetValueCountsArcherHordesAndKindlessHeroes)
{
	EXPECT_EQ(HordeAttackRanks::archerTargetValue(true, false, false, 300.0f, 700.0f), 500.0f);
	EXPECT_EQ(HordeAttackRanks::archerTargetValue(false, true, true, 0.0f, 700.0f), 700.0f);
	EXPECT_EQ(HordeAttackRanks::archerTargetValue(false, false, true, 600.0f, 700.0f), 600.0f);
	EXPECT_EQ(HordeAttackRanks::archerTargetValue(false, true, false, 0.0f, 700.0f), 0.0f);
}

TEST(HordeFormation, BowAttackMoveKeepsRouteWithoutTargetInReach)
{
	HordeAttackMoveSearch<int> search(300.0f);
	int outside = 1;
	search.consider(&outside, 301.0f * 301.0f);
	EXPECT_EQ(search.target, nullptr);
}

TEST(HordeFormation, BowAttackMoveReachesAUnitByItsBodyRadiusBeyondTheSearchRadius)
{
	HordeAttackMoveSearch<int> search(304.0f);
	int ram = 1;
	search.consider(&ram, 324.0f * 324.0f, false, 19.0f);
	EXPECT_EQ(search.target, nullptr);
	search.consider(&ram, 306.0f * 306.0f, false, 19.0f);
	EXPECT_EQ(search.target, &ram);
}

TEST(HordeFormation, BowAttackMoveSearchesAtLeastAsFarAsItsBoostedBox)
{
	const HordeBowBox box{30, 50, 319};
	EXPECT_TRUE(box.contains({345, 0}, {1, 0}));
	HordeAttackMoveSearch<int> search(308.0f);
	int ram = 1;
	search.consider(&ram, 345.0f * 345.0f, false, HordeLayout::attackMoveExtraReach(300.0f, 250.0f, 19.0f));
	EXPECT_EQ(search.target, &ram);
	EXPECT_EQ(19.0f, HordeLayout::attackMoveExtraReach(250.0f, 250.0f, 19.0f));
	EXPECT_EQ(19.0f, HordeLayout::attackMoveExtraReach(200.0f, 250.0f, 19.0f));
}

TEST(HordeFormation, BowAttackMovePrefersUnitOverCloserTowerInEitherOrder)
{
	int tower = 1, unit = 2;
	HordeAttackMoveSearch<int> search(300.0f);
	search.consider(&tower, 100.0f * 100.0f, true);
	search.consider(&unit, 280.0f * 280.0f);
	EXPECT_EQ(search.target, &unit);
	search.consider(&tower, 100.0f * 100.0f, true);
	EXPECT_EQ(search.target, &unit);
}

TEST(HordeFormation, BowAttackMoveChoosesNearestTowerEdgeWithoutUnitInReach)
{
	int tower = 1, nearerTower = 2, unit = 3;
	HordeAttackMoveSearch<int> search(300.0f);
	search.consider(&unit, 301.0f * 301.0f);
	search.consider(&tower, 300.0f * 300.0f, true);
	EXPECT_EQ(search.target, &tower);
	search.consider(&nearerTower, 260.0f * 260.0f, true);
	EXPECT_EQ(search.target, &nearerTower);
}

TEST(HordeFormation, BowAttackMoveKeepsRouteWhenTowerEdgeIsOutOfReach)
{
	int tower = 1;
	HordeAttackMoveSearch<int> search(300.0f);
	search.consider(&tower, 301.0f * 301.0f, true);
	EXPECT_EQ(search.target, nullptr);
}

TEST(HordeFormation, MeleeAndMixedRanksKeepNormalAttackMoveSearch)
{
	HordeAttackRanks ranks;
	ranks.addWeapon(true);
	EXPECT_EQ(ranks.attackMoveRadius(250.0f, 50.0f), 0.0f);
	ranks.addWeapon(false);
	EXPECT_EQ(ranks.attackMoveRadius(250.0f, 50.0f), 0.0f);
}

TEST(HordeFormation, ABannerCarrierStrikesWhileTheHordesWeaponIsMelee)
{
	EXPECT_TRUE(HordeLayout::bannerCarrierCanAttack(false));
	EXPECT_FALSE(HordeLayout::bannerCarrierCanAttack(true));
}

namespace
{
const std::vector<HordeObstacle> barracks = {
	{{75, 0}, 8}, {{81.27f, -14.2f}, 38.7f, 58}, {{51.7f, 37.6f}, 12.25f, 12.25f}
};
const std::vector<HordeObstacle> tower = {{{75, 0}, 30}};
}

TEST(HordeFormation, InitialSlotsRoundToTenBeforeCheckingTwentyUnitsOfClearance)
{
	EXPECT_TRUE(hordeSlotClear({20, 20}, barracks));
	EXPECT_FALSE(hordeSlotClear({20, 30}, barracks));
	EXPECT_TRUE(hordeSlotClear({10, 30}, barracks));
	EXPECT_TRUE(hordeSlotClear({14.99f, 25}, barracks));
	EXPECT_FALSE(hordeSlotClear({15, 25}, barracks));
	EXPECT_FALSE(hordeSlotClear({30, 20}, tower));
	EXPECT_TRUE(hordeSlotClear({30, 30}, tower));
}

TEST(HordeFormation, InitialSlotsUseLargestClearSixteenthUnlessCenterBlocked)
{
	EXPECT_EQ(initialHordeSteps({}, {31.6129f, 0}, barracks), 12);
	EXPECT_EQ(initialHordeSteps({}, {31.6129f, 40}, barracks), 9);
	EXPECT_EQ(initialHordeSteps({}, {45.85366f, 40}, barracks), 8);
	EXPECT_EQ(initialHordeSteps({}, {45.85366f, 40}, tower), 15);
	EXPECT_EQ(initialHordeSteps({75, 0}, {85, 0}, tower), 16);
	EXPECT_EQ(initialHordeSteps({}, {-40, 0}, tower), 16);
}

TEST(HordeFormation, ShouldAdvanceHordeOrderAdvancesFreshOrderOffRefresh)
{
	EXPECT_TRUE(HordeLayout::shouldAdvanceHordeOrder(false, true));
	EXPECT_TRUE(HordeLayout::shouldAdvanceHordeOrder(true, false));
	EXPECT_FALSE(HordeLayout::shouldAdvanceHordeOrder(false, false));
}

TEST(HordeFormation, BlockedAttackMoveRetriesOnlyOnRefreshAfterFirstAttempt)
{
	bool fresh = true;
	int attempts = 0;
	for (int frame = 21; frame <= 27; ++frame)
	{
		if (HordeLayout::shouldAdvanceHordeOrder(frame % 2 == 0, fresh))
		{
			fresh = false;
			++attempts;
		}
		EXPECT_EQ(attempts, 1 + (frame - 20) / 2);
	}
}

TEST(HordeFormation, CavalryStartRequiresAWheeledRankMember)
{
	HordeLayout::RiderRanks ranks;
	ranks.include(false, true);
	ranks.include(true, false);
	EXPECT_FALSE(ranks.usesCavalryStart(true));
	ranks.include(true, true);
	EXPECT_TRUE(ranks.usesCavalryStart(true));
	EXPECT_FALSE(ranks.usesCavalryStart(false));
}

TEST(HordeFormation, ARidingHordeWhoseMenAllWalkMarchesLikeAFootHorde)
{
	HordeLayout::RiderRanks vanguard;
	vanguard.include(true, false);
	EXPECT_TRUE(vanguard.marchesOnFoot(true, true));
	EXPECT_FALSE(vanguard.marchesOnFoot(true, false));
	vanguard.include(true, true);
	EXPECT_FALSE(vanguard.marchesOnFoot(true, true));
	EXPECT_TRUE(HordeLayout::RiderRanks{}.marchesOnFoot(false, true));
	EXPECT_TRUE(HordeLayout::RiderRanks{}.marchesOnFoot(false, false));
}

TEST(HordeFormation, OneFootSoldierInTheRanksEndsAPureRidingHorde)
{
	HordeLayout::RiderRanks ranks;
	EXPECT_FALSE(ranks.onlyRiders());
	ranks.include(true, true);
	ranks.include(false, false);
	EXPECT_TRUE(ranks.onlyRiders());
	ranks.include(true, false);
	EXPECT_FALSE(ranks.onlyRiders());
	EXPECT_TRUE(ranks.usesCavalryStart(true));
}

TEST(HordeFormation, DirectRidersRequireUniformRanksAndAnUnreformedPlainMove)
{
	HordeLayout::RiderRanks ranks;
	ranks.include(true, true);
	ranks.include(false, false);
	EXPECT_TRUE(ranks.directTravel(true, false, false, false));
	EXPECT_FALSE(ranks.directTravel(false, false, false, false));
	EXPECT_FALSE(ranks.directTravel(true, true, false, false));
	EXPECT_FALSE(ranks.directTravel(true, false, true, false));
	EXPECT_FALSE(ranks.directTravel(true, false, false, true));
	ranks.include(true, false);
	EXPECT_FALSE(ranks.directTravel(true, false, false, false));
}

TEST(HordeFormation, RiderWaitsForForwardSlotAndInitialHeadingOnly)
{
	EXPECT_EQ(HordeLayout::riderStep(20, -1, 0, true, false, 21), 0);
	EXPECT_EQ(HordeLayout::riderStep(2.5f, 2, 0, false, false, 21), 0);
	EXPECT_EQ(HordeLayout::riderStep(3, 3, 0, true, false, 21), 0);
	EXPECT_EQ(HordeLayout::riderStep(4.5f, 1, -0.3f, false, false, 21), 0);
	EXPECT_EQ(HordeLayout::riderStep(4.5f, 1, -0.3f, true, false, 21), 4.5f);
	EXPECT_EQ(HordeLayout::riderStep(19.29f, 1, 0.26f, false, false, 21), 19.29f);
	EXPECT_EQ(HordeLayout::riderStep(40, 1, 0, false, false, 21), 21);
	EXPECT_EQ(HordeLayout::riderStep(40, 1, 2, true, false, 23), 23);
	EXPECT_EQ(HordeLayout::riderStep(2.5f, -2, 2, false, true, 21), 2.5f);
}

TEST(HordeFormation, SingleCrushableVictimOnlyDelaysTheFirstDistantRelease)
{
	using Release = HordeLayout::MeleeRelease;
	const auto release = [](float distance, bool first, bool crush, int level, int resistance, bool combo)
	{
		return HordeLayout::meleeRelease(distance * distance, 50.0f, 8.0f, 9.5f, 10.0f,
			first, crush, level, resistance, combo);
	};
	EXPECT_EQ(release(75, true, true, 1, 0, false), Release::Approach);
	EXPECT_EQ(release(75, false, true, 1, 0, false), Release::Engage);
	EXPECT_EQ(release(33.5f, true, true, 1, 0, false), Release::Engage);
	EXPECT_EQ(release(75, true, true, 1, 2, false), Release::Engage);
	EXPECT_EQ(release(75, true, true, 0, 0, false), Release::Engage);
	EXPECT_EQ(release(75, true, false, 1, 0, false), Release::Engage);
	EXPECT_EQ(release(75, true, true, 1, 0, true), Release::Legacy);
	EXPECT_EQ(release(78, false, true, 1, 0, false), Release::Approach);
}

TEST(HordeFormation, GondorFighterHordeEngagesWithoutACrushApproach)
{
	HordeLayout::RiderRanks ranks;
	ranks.include(true, false);
	EXPECT_EQ(HordeLayout::meleeRelease(75.0f * 75.0f, 54.08327f, 8.0f, 9.5f, 10.0f,
		true, ranks.usesCrushApproach(true, false), 1, 0, false), HordeLayout::MeleeRelease::Engage);
	ranks.include(true, true);
	EXPECT_TRUE(ranks.usesCrushApproach(true, false));
	EXPECT_FALSE(ranks.usesCrushApproach(false, false));
}

TEST(HordeFormation, UnitLocomotorAnchorDefersOnlyTheDistantFirstCrush)
{
	HordeLayout::RiderRanks ranks;
	ranks.include(true, false);
	const auto release = [&](float distance, bool first)
	{
		return HordeLayout::meleeRelease(distance * distance, 50.0f, 8.0f, 9.5f, 10.0f,
			first, ranks.usesCrushApproach(true, true), 1, 0, false);
	};
	EXPECT_EQ(release(75.0f, true), HordeLayout::MeleeRelease::Approach);
	EXPECT_EQ(release(75.0f, false), HordeLayout::MeleeRelease::Engage);
	EXPECT_EQ(release(31.1f, true), HordeLayout::MeleeRelease::Engage);
	EXPECT_FALSE(ranks.usesCrushApproach(false, true));
}

TEST(HordeAttackRanks, OnlyRangedHordesKeepTheirStoppingRanks)
{
	EXPECT_TRUE((HordeAttackRanks{true, false}.usesMeleeRelease(true)));
	EXPECT_TRUE((HordeAttackRanks{true, false}.usesMeleeRelease(false)));
	EXPECT_FALSE((HordeAttackRanks{true, true}.usesMeleeRelease(true)));
	EXPECT_TRUE((HordeAttackRanks{true, true}.usesMeleeRelease(false)));
	EXPECT_FALSE((HordeAttackRanks{false, true}.usesMeleeRelease(false)));
}

TEST(HordeFormation, APausedMemberStepsStraightToItsPlaceAtOwnSpeed)
{
	EXPECT_FALSE(HordeLayout::directFootArrival(false, false, false, true, false));
	EXPECT_TRUE(HordeLayout::openingPauseArrival(true, false));
	EXPECT_FALSE(HordeLayout::openingPauseArrival(false, false));
	EXPECT_FALSE(HordeLayout::openingPauseArrival(true, true));
	EXPECT_FLOAT_EQ(HordeLayout::footDirectSlotStep(12.727f, 11.0f), 11.0f);
	EXPECT_FLOAT_EQ(HordeLayout::footDirectSlotStep(12.727f - 11.0f, 11.0f), 12.727f - 11.0f);
	EXPECT_FLOAT_EQ(HordeLayout::footDirectSlotStep(std::hypot(3.0f, 4.0f), 11.0f), 5.0f);
	EXPECT_FLOAT_EQ(HordeLayout::footDirectSlotStep(0.0f, 11.0f), 0.0f);
	EXPECT_FLOAT_EQ(HordeLayout::footDirectSlotStep(std::hypot(12.0f, 16.0f), 12.0f), 12.0f);
}

TEST(HordeFormation, APausedMemberWalksToItsPlaceWhileItStillTurns)
{
	EXPECT_TRUE(HordeLayout::waitsForFacing(true, false, false));
	EXPECT_FALSE(HordeLayout::waitsForFacing(true, false, true));
	EXPECT_FALSE(HordeLayout::waitsForFacing(true, true, false));
	EXPECT_FALSE(HordeLayout::waitsForFacing(false, false, false));
}

TEST(HordeFormation, AFootSoldierFacesALongStepOfTheOpeningPauseAtOnce)
{
	const HordeLayout::OpeningStep step{true, true, false, false, false, true};
	EXPECT_TRUE(HordeLayout::facesOpeningStep(step, 7.73f));
	EXPECT_TRUE(HordeLayout::facesOpeningStep(step, 2.001f));
	EXPECT_FALSE(HordeLayout::facesOpeningStep(step, 2.0f));
	EXPECT_FALSE(HordeLayout::facesOpeningStep(step, 0.0f));
}

TEST(HordeFormation, OnlyAPlainFootSoldierInTheOpeningPauseFacesHisStepAtOnce)
{
	const HordeLayout::OpeningStep plain{true, true, false, false, false, true};
	const auto facesWith = [&](auto change) {
		HordeLayout::OpeningStep step = plain;
		change(step);
		return HordeLayout::facesOpeningStep(step, 7.73f);
	};
	EXPECT_TRUE(facesWith([](auto&) {}));
	EXPECT_FALSE(facesWith([](auto& step) { step.openingPause = false; }));
	EXPECT_FALSE(facesWith([](auto& step) { step.stopped = false; }));
	EXPECT_FALSE(facesWith([](auto& step) { step.backing = true; }));
	EXPECT_FALSE(facesWith([](auto& step) { step.rider = true; }));
	EXPECT_FALSE(facesWith([](auto& step) { step.mixedRanks = true; }));
	EXPECT_FALSE(facesWith([](auto& step) { step.walksOnTwoLegs = false; }));
}

TEST(HordeFormationTest, CentreMemberIsNearestThePlainFloatMeanOfThePositions)
{
	const std::vector<HordePoint> outriders{{988.1818f, 3700.0f}, {988.1818f, 3720.0f}, {988.1818f, 3680.0f},
		{988.1818f, 3740.0f}, {988.1818f, 3660.0f}, {953.1818f, 3700.0f}, {953.1818f, 3720.0f},
		{953.1818f, 3680.0f}, {953.1818f, 3740.0f}, {953.1818f, 3660.0f}};
	EXPECT_EQ(HordeLayout::centreIndex(outriders), 5u);
}

TEST(HordeFormationTest, FirstMemberWinsAnExactCentreTie)
{
	EXPECT_EQ(HordeLayout::centreIndex({{10.0f, 0.0f}, {30.0f, 0.0f}}), 0u);
	EXPECT_EQ(HordeLayout::centreIndex({{30.0f, 0.0f}, {10.0f, 0.0f}}), 0u);
}

TEST(HordeFormationTest, CentreMeanMultipliesTheSumByTheReciprocalOfTheCount)
{
	const std::vector<HordePoint> ten{{2156.5146f, 3708.4854f}, {2163.9387f, 3659.0396f},
		{2152.8027f, 3733.2083f}, {2160.2266f, 3683.7625f}, {2149.0906f, 3757.9312f},
		{2176.2930f, 3711.4551f}, {2183.7170f, 3662.0093f}, {2172.5811f, 3736.1780f},
		{2180.0049f, 3686.7322f}, {2168.8689f, 3760.9009f}};
	EXPECT_EQ(HordeLayout::centreIndex(ten), 5u);
	const std::vector<HordePoint> six{{365.8540f, 3707.5493f}, {365.8653f, 3692.5493f},
		{365.8409f, 3725.0493f}, {365.8784f, 3675.0493f}, {365.8279f, 3742.5493f},
		{365.8914f, 3657.5493f}};
	EXPECT_EQ(HordeLayout::centreIndex(six), 0u);
}

TEST(HordeFormationTest, OnlySeatedLivingMembersThatHaveJoinedCountInMelee)
{
	EXPECT_TRUE(HordeLayout::countsInMelee(false, false, true));
	EXPECT_FALSE(HordeLayout::countsInMelee(false, true, true));
	EXPECT_FALSE(HordeLayout::countsInMelee(true, false, true));
	EXPECT_FALSE(HordeLayout::countsInMelee(false, false, false));
}

TEST(HordeFormation, TheVetoOfAHordeCountsWhenOnlyItsMemberIsOffered)
{
	EXPECT_TRUE(HordeAttackRanks::rejectsOffered(0.0f, -1.0f));
	EXPECT_TRUE(HordeAttackRanks::rejectsOffered(-1.0f, 500.0f));
	EXPECT_FALSE(HordeAttackRanks::rejectsOffered(0.0f, 500.0f));
}

TEST(HordeFormation, ATargetTakenAgainStartsItsBeatThere)
{
	HordeChase chase;
	EXPECT_FALSE(chase.halts(7, 10, 500.0f, 0.0f, 90.0f, 10.0f));
	chase.take(7, 13, 490.0f, 0.0f);
	EXPECT_FALSE(chase.halts(7, 14, 488.0f, 0.0f, 30.0f, 10.0f));
	EXPECT_FALSE(chase.halts(7, 15, 485.0f, 0.0f, 30.0f, 10.0f));
	EXPECT_TRUE(chase.halts(7, 18, 480.0f, 0.0f, 30.0f, 10.0f));
}

TEST(HordeFormation, AChaseEndsWhenTheTargetIsNoLongerAnEnemy)
{
	EXPECT_TRUE(HordeAttackRanks::keepsChasing(true, true, true));
	EXPECT_FALSE(HordeAttackRanks::keepsChasing(false, true, true));
	EXPECT_FALSE(HordeAttackRanks::keepsChasing(false, false, true));
	EXPECT_FALSE(HordeAttackRanks::keepsChasing(true, true, false));
	EXPECT_FALSE(HordeAttackRanks::keepsChasing(true, false, true));
	EXPECT_FALSE(HordeAttackRanks::keepsChasing(true, false, false));
}

TEST(HordeFormation, ARankThatMayNotAttackNowDoesNotCountForAStrike)
{
	EXPECT_TRUE(HordeAttackRanks::memberCountsForStrike(false, true, true));
	EXPECT_FALSE(HordeAttackRanks::memberCountsForStrike(false, false, true));
	EXPECT_FALSE(HordeAttackRanks::memberCountsForStrike(false, true, false));
	EXPECT_FALSE(HordeAttackRanks::memberCountsForStrike(true, true, true));
}

TEST(HordeFormation, AnIdleHordeSeesUnitsToTheSideAndAComputersAllRound)
{
	EXPECT_EQ(HordeAttackRanks::idleScanVision(0.5f, true, false, true, false, false), 1.0f);
	EXPECT_EQ(HordeAttackRanks::idleScanVision(0.25f, true, false, true, true, false), 0.25f);
	EXPECT_EQ(HordeAttackRanks::idleScanVision(0.25f, true, false, false, true, false), 1.0f);
	EXPECT_EQ(HordeAttackRanks::idleScanVision(0.5f, true, false, false, false, false), 1.0f);
	EXPECT_EQ(HordeAttackRanks::idleScanVision(0.5f, false, false, true, false, false), 0.5f);
	EXPECT_EQ(HordeAttackRanks::idleScanVision(0.25f, false, false, false, true, false), 0.25f);
	EXPECT_EQ(HordeAttackRanks::idleScanVision(0.5f, true, true, true, false, false), 0.5f);
	EXPECT_EQ(HordeAttackRanks::idleScanVision(0.25f, true, true, false, true, false), 0.25f);
}

TEST(HordeFormation, AHumanHordeUnderAnOrderKeepsItsCone)
{
	EXPECT_EQ(HordeAttackRanks::idleScanVision(0.5f, true, false, true, false, true), 0.5f);
	EXPECT_EQ(HordeAttackRanks::idleScanVision(0.25f, true, false, false, true, true), 1.0f);
}
