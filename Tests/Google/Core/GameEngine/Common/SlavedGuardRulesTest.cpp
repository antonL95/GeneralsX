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
}
