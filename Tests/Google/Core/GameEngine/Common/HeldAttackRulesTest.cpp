#include <gtest/gtest.h>
#include "GameLogic/HeldAttackRules.h"

namespace
{
enum Command { Stop, Move, Guard, Attack, AICMD_GUARD_RETALIATE, AICMD_MOVE_AWAY_FROM_UNIT };
struct Order
{
	int m_cmdSource = 0;
	bool m_retailPlannerOrder = false;
	bool m_idleStructureAttack = false;
};
struct Transfer
{
	int source = 0;
	bool flags[2]{};
	int index = 0;
	void xferUser(void* value, unsigned size)
	{
		ASSERT_EQ(sizeof(source), size);
		std::swap(source, *static_cast<int*>(value));
	}
	void xferBool(bool* value) { std::swap(flags[index++], *value); }
};
}

TEST(HeldAttackRules, OnlyReactionsAreIgnoredWhileAnAttackIsPending)
{
	for (auto cmd : {Stop, Move, Guard, Attack, AICMD_GUARD_RETALIATE, AICMD_MOVE_AWAY_FROM_UNIT})
	{
		EXPECT_FALSE(HeldAttackRules::ignoreReaction(false, cmd));
		EXPECT_EQ(cmd == AICMD_GUARD_RETALIATE || cmd == AICMD_MOVE_AWAY_FROM_UNIT, HeldAttackRules::ignoreReaction(true, cmd));
	}
}

TEST(HeldAttackRules, DeferredPlannerAttackRetainsItsObjective)
{
	EXPECT_TRUE(HeldAttackRules::accepted(true, true, false));
	EXPECT_FALSE(HeldAttackRules::accepted(true, false, false));
	EXPECT_FALSE(HeldAttackRules::accepted(false, true, false));
	EXPECT_TRUE(HeldAttackRules::accepted(true, false, true));
}

TEST(HeldAttackRules, SourceAndFlagsSurviveDeferralAndTransfer)
{
	for (Order original : {Order{1, true, false}, Order{2, false, true}, Order{0, false, false}})
	{
		HeldAttackRules::Context<int, bool> saved, loaded;
		saved.store(original);
		Transfer stream;
		saved.xfer(stream);
		EXPECT_EQ(original.m_cmdSource, stream.source);
		stream.index = 0;
		loaded.xfer(stream);
		Order restored;
		loaded.restore(restored);
		EXPECT_EQ(original.m_cmdSource, restored.m_cmdSource);
		EXPECT_EQ(original.m_retailPlannerOrder, restored.m_retailPlannerOrder);
		EXPECT_EQ(original.m_idleStructureAttack, restored.m_idleStructureAttack);
	}
}

TEST(HeldAttackRules, OldIdleDeadlineCannotFinishNewFirstReload)
{
	EXPECT_FALSE(HeldAttackRules::applyIdleDeadline(true, 0, 10, 10));
	EXPECT_FALSE(HeldAttackRules::applyIdleDeadline(true, 26, 10, 30));
	EXPECT_TRUE(HeldAttackRules::applyIdleDeadline(true, 20, 10, 30));
	EXPECT_TRUE(HeldAttackRules::applyIdleDeadline(false, 0, 1, 10));
}
