#include <gtest/gtest.h>

#include "GameLogic/SlavedGuardRules.h"

namespace
{
using SlavedGuardRules::GuardOrderKind;
using SlavedGuardRules::selectGuardOrder;

TEST(SlavedGuardRulesTest, WithinPositiveGuardMaxRangeUsesAttackMove)
{
	EXPECT_EQ(selectGuardOrder(true, 100.0f, 99.0f * 99.0f), GuardOrderKind::AttackMove);
	EXPECT_EQ(selectGuardOrder(true, 100.0f, 100.0f * 100.0f), GuardOrderKind::AttackMove);
}

TEST(SlavedGuardRulesTest, BeyondGuardMaxRangeKeepsPlainMove)
{
	EXPECT_EQ(selectGuardOrder(true, 100.0f, 101.0f * 101.0f), GuardOrderKind::Move);
}

TEST(SlavedGuardRulesTest, ZeroGuardMaxRangeWithOffsetKeepsPlainMove)
{
	EXPECT_EQ(selectGuardOrder(true, 0.0f, 0.0f), GuardOrderKind::Move);
	EXPECT_EQ(selectGuardOrder(true, 0.0f, 25.0f * 25.0f), GuardOrderKind::Move);
}

TEST(SlavedGuardRulesTest, NoGuardDecisionIssuesNoCommand)
{
	EXPECT_EQ(selectGuardOrder(false, 100.0f, 50.0f * 50.0f), GuardOrderKind::None);
	EXPECT_EQ(selectGuardOrder(false, 0.0f, 0.0f), GuardOrderKind::None);
}

constexpr float RANGE = 75.0f;

GuardOrderKind orderAt(float distance, SlavedGuardRules::GuardSituation guard)
{
	guard.outsideRange = distance * distance > RANGE * RANGE;
	return SlavedGuardRules::guardOrderFor(guard, RANGE, distance * distance);
}

TEST(SlavedGuardRulesTest, OnlyGuardsOfAFreeMobileLeaderWithoutWanderOffsetOrLeashFinishTheirMarch)
{
	const SlavedGuardRules::GuardScope hero{.guardMaxRange = RANGE, .masterIsMobile = true};
	EXPECT_TRUE(finishesPeacefulMarch(hero));
	const auto with = [&](auto change) {
		auto scope = hero;
		change(scope);
		return finishesPeacefulMarch(scope);
	};
	EXPECT_FALSE(with([](auto& scope) { scope.guardMaxRange = 0.0f; }));
	EXPECT_FALSE(with([](auto& scope) { scope.wanderRange = 30.0f; }));
	EXPECT_FALSE(with([](auto& scope) { scope.leashRange = 200.0f; }));
	EXPECT_FALSE(with([](auto& scope) { scope.hasOffset = true; }));
	EXPECT_FALSE(with([](auto& scope) { scope.masterIsMobile = false; }));
	EXPECT_FALSE(with([](auto& scope) { scope.masterIsContained = true; }));
}

TEST(SlavedGuardRulesTest, AnIdleGuardAttackMovesToHisPostFromAnyDistanceEvenWithAStaleAttackStatus)
{
	EXPECT_EQ(orderAt(200.0f, {.finishesPeacefulMarch = true, .idle = true}), GuardOrderKind::AttackMove);
	EXPECT_EQ(orderAt(200.0f, {.finishesPeacefulMarch = true, .idle = true, .attackStatus = true}), GuardOrderKind::AttackMove);
	EXPECT_EQ(orderAt(40.0f, {.finishesPeacefulMarch = true, .idle = true, .awayFromPost = true}), GuardOrderKind::AttackMove);
	EXPECT_EQ(orderAt(40.0f, {.finishesPeacefulMarch = true, .idle = true}), GuardOrderKind::None);
}

TEST(SlavedGuardRulesTest, AMarchingGuardGoesHomeOnlyWhenHeFightsBeyondHisRange)
{
	const SlavedGuardRules::GuardSituation march{.finishesPeacefulMarch = true, .attackMovesForMaster = true, .goalAwayFromPost = true};
	const auto fighting = [&](bool status, bool victim) {
		auto guard = march;
		guard.attackStatus = status;
		guard.hasVictim = victim;
		return guard;
	};
	EXPECT_EQ(orderAt(200.0f, march), GuardOrderKind::None);
	EXPECT_EQ(orderAt(200.0f, fighting(true, false)), GuardOrderKind::Move);
	EXPECT_EQ(orderAt(200.0f, fighting(false, true)), GuardOrderKind::Move);
	EXPECT_EQ(orderAt(200.0f, fighting(true, true)), GuardOrderKind::Move);
	EXPECT_EQ(orderAt(RANGE, fighting(true, true)), GuardOrderKind::None);
}

TEST(SlavedGuardRulesTest, OtherGuardsAndOtherMovesKeepTheirOrders)
{
	EXPECT_EQ(orderAt(200.0f, {.idle = true}), GuardOrderKind::Move);
	EXPECT_EQ(orderAt(200.0f, {.attackMovesForMaster = true, .goalAwayFromPost = true}), GuardOrderKind::Move);
	EXPECT_EQ(orderAt(200.0f, {.attackMovesForMaster = true, .attackStatus = true}), GuardOrderKind::None);
	EXPECT_EQ(orderAt(200.0f, {.finishesPeacefulMarch = true, .goalAwayFromPost = true}), GuardOrderKind::Move);
	EXPECT_EQ(orderAt(200.0f, {.finishesPeacefulMarch = true, .hasVictim = true}), GuardOrderKind::Move);
	EXPECT_EQ(orderAt(200.0f, {.finishesPeacefulMarch = true, .attackStatus = true}), GuardOrderKind::None);
}
}
