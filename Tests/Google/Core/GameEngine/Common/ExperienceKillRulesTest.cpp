#include <gtest/gtest.h>

#include <vector>

#include "GameLogic/ExperienceLevelRules.h"

TEST(ExperienceKillRulesTest, HordeOfEightKillingAwardFourCreditsContainerAndEveryMember)
{
	const ExperienceLevelRules::ExperienceKillShare share =
		ExperienceLevelRules::computeKillShare(4.0f, true, 2.0f);
	EXPECT_FLOAT_EQ(share.recipient, 4.0f);
	EXPECT_FLOAT_EQ(share.member, 4.0f);

	std::vector<float> members(8, 0.0f);
	for (float& xp : members)
		xp += share.member;
	for (float xp : members)
		EXPECT_FLOAT_EQ(xp, 4.0f);
}

TEST(ExperienceKillRulesTest, SingleUnitKillingAwardFourGetsMultiplayerMultiplier)
{
	const ExperienceLevelRules::ExperienceKillShare share =
		ExperienceLevelRules::computeKillShare(4.0f, false, 2.0f);
	EXPECT_FLOAT_EQ(share.recipient, 8.0f);
	EXPECT_FLOAT_EQ(share.member, 0.0f);
}

TEST(ExperienceKillRulesTest, HordeKillingAwardThirtyCreditsContainerAndMembersThirtyEach)
{
	const ExperienceLevelRules::ExperienceKillShare share =
		ExperienceLevelRules::computeKillShare(30.0f, true, 2.0f);
	EXPECT_FLOAT_EQ(share.recipient, 30.0f);
	EXPECT_FLOAT_EQ(share.member, 30.0f);
}

TEST(ExperienceKillRulesTest, NonPositiveAwardGrantsNothing)
{
	const ExperienceLevelRules::ExperienceKillShare share =
		ExperienceLevelRules::computeKillShare(0.0f, true, 2.0f);
	EXPECT_FLOAT_EQ(share.recipient, 0.0f);
	EXPECT_FLOAT_EQ(share.member, 0.0f);
}
