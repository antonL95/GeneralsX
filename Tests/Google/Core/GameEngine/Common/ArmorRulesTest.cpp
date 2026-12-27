#include <gtest/gtest.h>

#include "GameLogic/ArmorRules.h"

namespace
{
int blowsToKill(float health, float blow, float percent)
{
	const float coefficient = ArmorRules::coefficientFromPercent(percent);
	int blows = 0;
	while (health > 0.0f)
	{
		const float damage = blow * coefficient;
		health -= damage;
		++blows;
	}
	return blows;
}
}

TEST(ArmorRulesTest, VictimOutlivesBlowsThatAddUpToItsHealthOnPaper)
{
	EXPECT_EQ(blowsToKill(2400.0f, 200.0f, 20.0f), 61);
	EXPECT_EQ(blowsToKill(2400.0f, 80.0f, 20.0f), 151);
	EXPECT_EQ(blowsToKill(2400.0f, 250.0f, 15.0f), 65);
	EXPECT_EQ(blowsToKill(2400.0f, 100.0f, 30.0f), 81);
	EXPECT_EQ(blowsToKill(350.0f, 62.5f, 80.0f), 8);
}

TEST(ArmorRulesTest, ExactPercentKillsOnTheExactSum)
{
	EXPECT_EQ(blowsToKill(2400.0f, 150.0f, 50.0f), 32);
	EXPECT_EQ(blowsToKill(2400.0f, 100.0f, 100.0f), 24);
	EXPECT_EQ(ArmorRules::coefficientFromPercent(0.0f), 0.0f);
	EXPECT_EQ(ArmorRules::coefficientFromPercent(100.0f), 1.0f);
}
