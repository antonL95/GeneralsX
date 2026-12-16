#include <gtest/gtest.h>

#include "GameLogic/AttackRetaliationRules.h"

TEST(AttackRetaliationRulesTest, RetaliationRequiresGeneralAndSpecificAttackAbility)
{
	EXPECT_TRUE(AttackRetaliationRules::canStartRetaliation(true, true));
	EXPECT_FALSE(AttackRetaliationRules::canStartRetaliation(false, true));
	EXPECT_FALSE(AttackRetaliationRules::canStartRetaliation(true, false));
	EXPECT_FALSE(AttackRetaliationRules::canStartRetaliation(false, false));
}

TEST(AttackRetaliationRulesTest, ApproachAndChaseRequireAbilityToAttackExceptForProjectiles)
{
	EXPECT_TRUE(AttackRetaliationRules::canAdvanceTowardTarget(true, false));
	EXPECT_FALSE(AttackRetaliationRules::canAdvanceTowardTarget(false, false));
	EXPECT_TRUE(AttackRetaliationRules::canAdvanceTowardTarget(false, true));
	EXPECT_TRUE(AttackRetaliationRules::canAdvanceTowardTarget(true, true));
}
