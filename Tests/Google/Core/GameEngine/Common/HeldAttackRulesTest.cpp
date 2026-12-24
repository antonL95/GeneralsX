#include <gtest/gtest.h>
#include "GameLogic/HeldAttackRules.h"

namespace
{
enum Command { Stop, Move, Guard, Attack, AICMD_GUARD_RETALIATE, AICMD_MOVE_AWAY_FROM_UNIT };
struct Order
{
	int m_cmdSource = 0;
	bool m_idleStructureAttack = false;
};
struct Transfer
{
	int source = 0;
	bool flag = false;
	void xferUser(void* value, unsigned size)
	{
		ASSERT_EQ(sizeof(source), size);
		std::swap(source, *static_cast<int*>(value));
	}
	void xferBool(bool* value) { std::swap(flag, *value); }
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

TEST(HeldAttackRules, SourceAndFlagsSurviveDeferralAndTransfer)
{
	for (Order original : {Order{1, false}, Order{2, true}, Order{0, false}})
	{
		HeldAttackRules::Context<int, bool> saved, loaded;
		saved.store(original);
		Transfer stream;
		saved.xfer(stream);
		EXPECT_EQ(original.m_cmdSource, stream.source);
		loaded.xfer(stream);
		Order restored;
		loaded.restore(restored);
		EXPECT_EQ(original.m_cmdSource, restored.m_cmdSource);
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

TEST(HeldAttackRules, PlannerWaitsOnlyForTheFirstHoldingReload)
{
	struct Unit
	{
		bool holds;
		unsigned shot;
		bool isHoldingForFirstReload(unsigned frame) const { return holds && !shot && frame < 26; }
	};
	EXPECT_FALSE(HeldAttackRules::availableToPlanner(Unit{true, 0}, 11));
	EXPECT_FALSE(HeldAttackRules::availableToPlanner(Unit{true, 0}, 25));
	EXPECT_TRUE(HeldAttackRules::availableToPlanner(Unit{true, 0}, 26));
	EXPECT_TRUE(HeldAttackRules::availableToPlanner(Unit{false, 0}, 11));
	EXPECT_TRUE(HeldAttackRules::availableToPlanner(Unit{true, 12}, 20));
}

TEST(HeldAttackRules, HeldAttackOutlivesFearThatOutlastsTheHold)
{
	EXPECT_FALSE(HeldAttackRules::mayRelease(true, false));
	EXPECT_FALSE(HeldAttackRules::mayRelease(true, true));
	EXPECT_FALSE(HeldAttackRules::mayRelease(false, false));
	EXPECT_TRUE(HeldAttackRules::mayRelease(false, true));
}

TEST(HeldAttackRules, UnitWithAHeldAttackIsNotIdle)
{
	EXPECT_TRUE(HeldAttackRules::idleForOthers(true, false));
	EXPECT_FALSE(HeldAttackRules::idleForOthers(true, true));
	EXPECT_FALSE(HeldAttackRules::idleForOthers(false, false));
	EXPECT_FALSE(HeldAttackRules::idleForOthers(false, true));
}

namespace
{
bool attacksAfterFear(int ownerBefore, int ownerDuringFear)
{
	bool held = true;
	EXPECT_FALSE(HeldAttackRules::mayRelease(false, false));
	held = held && HeldAttackRules::survivesOwnerChange(ownerBefore, ownerDuringFear);
	return held && HeldAttackRules::mayRelease(false, true);
}
}

TEST(HeldAttackRules, ChangeOfOwnerDuringFearDropsTheHeldAttack)
{
	EXPECT_FALSE(attacksAfterFear(1, 2));
}

TEST(HeldAttackRules, HeldAttackGoesOffAfterFearUnderTheSameOwner)
{
	EXPECT_TRUE(attacksAfterFear(1, 1));
}
