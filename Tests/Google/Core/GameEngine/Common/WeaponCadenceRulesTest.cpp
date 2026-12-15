#include <gtest/gtest.h>

#include "GameLogic/WeaponCadenceRules.h"

namespace
{
struct Hero
{
	unsigned delay;
	unsigned firing;
	unsigned preAttack;
	unsigned interval;
};

unsigned intervalOf(const Hero& hero)
{
	return WeaponCadenceRules::shotCooldownFrames(hero.delay, hero.firing) +
		WeaponCadenceRules::preAttackFrames(hero.preAttack) - WeaponCadenceRules::PRE_ATTACK_HEAD_START;
}
}

TEST(WeaponCadenceRulesTest, FiveMeasuredHeroesSwingAtTheirMeasuredIntervals)
{
	const Hero heroes[] = {
		{700, 600, 600, 7},
		{1000, 600, 600, 9},
		{600, 600, 433, 7},
		{1000, 1000, 600, 9},
		{997, 900, 633, 10},
	};
	for (const Hero& hero : heroes)
		EXPECT_EQ(intervalOf(hero), hero.interval) << hero.delay << " " << hero.firing << " " << hero.preAttack;
}

TEST(WeaponCadenceRulesTest, TheDelayCountsWholeFramesAndTheFiringDurationRoundsUp)
{
	EXPECT_EQ(WeaponCadenceRules::shotCooldownFrames(700, 0), 5u);
	EXPECT_EQ(WeaponCadenceRules::shotCooldownFrames(0, 700), 6u);
	EXPECT_EQ(WeaponCadenceRules::shotCooldownFrames(1666, 766), 10u);
}

TEST(WeaponCadenceRulesTest, ALongFiringDurationHoldsTheNextShotBackPastTheDelay)
{
	EXPECT_EQ(WeaponCadenceRules::shotCooldownFrames(500, 1000), 7u);
	EXPECT_EQ(WeaponCadenceRules::shotCooldownFrames(1000, 600), 7u);
}

TEST(WeaponCadenceRulesTest, OnlyPerShotWeaponsWithoutAClipFollowTheRule)
{
	EXPECT_TRUE(WeaponCadenceRules::appliesTo(true, 0, 700));
	EXPECT_FALSE(WeaponCadenceRules::appliesTo(false, 0, 700));
	EXPECT_FALSE(WeaponCadenceRules::appliesTo(true, 3, 700));
	EXPECT_FALSE(WeaponCadenceRules::appliesTo(true, 0, 0));
}
