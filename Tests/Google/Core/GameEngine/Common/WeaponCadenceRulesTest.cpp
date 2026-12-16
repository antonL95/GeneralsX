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

TEST(WeaponCadenceRulesTest, ClipReloadCadenceMatchesTheThreeMeasuredBowIntervals)
{
	EXPECT_TRUE(WeaponCadenceRules::usesFixedPerPositionReloadCadence(true, 1, 0, 0, 0, false));
	EXPECT_FALSE(WeaponCadenceRules::usesFixedPerPositionReloadCadence(false, 1, 0, 0, 0, false));
	EXPECT_FALSE(WeaponCadenceRules::usesFixedPerPositionReloadCadence(true, 0, 0, 0, 0, false));
	EXPECT_EQ(WeaponCadenceRules::clipReloadCadence(RotwkDuration::clipReloadFrames(RotwkDuration::retailFrames(1000))), 5u);
	EXPECT_EQ(WeaponCadenceRules::clipReloadCadence(RotwkDuration::clipReloadFrames(RotwkDuration::retailFrames(1200))), 9u);
	EXPECT_EQ(WeaponCadenceRules::clipReloadCadence(RotwkDuration::clipReloadFrames(RotwkDuration::retailFrames(1300))), 9u);
	EXPECT_EQ(WeaponCadenceRules::clipReloadCadence(RotwkDuration::clipReloadFrames(RotwkDuration::retailFrames(1467))), 9u);
	EXPECT_EQ(WeaponCadenceRules::clipReloadCadence(RotwkDuration::clipReloadFrames(RotwkDuration::retailFrames(1600))), 9u);
	EXPECT_EQ(WeaponCadenceRules::clipReloadCadence(RotwkDuration::clipReloadFrames(RotwkDuration::retailFrames(1667))), 11u);
	EXPECT_EQ(WeaponCadenceRules::clipReloadCadence(0), 0u);
}

TEST(WeaponCadenceRulesTest, HordeArcherAndDelayBowsAreExcludedFromFixedPerPositionCadence)
{
	const unsigned gondorAndWoodmenRandom = RotwkDuration::retailFrames(200);
	const unsigned eliteDelay = RotwkDuration::retailFrames(1500);
	const unsigned haldirDelay = RotwkDuration::retailFrames(1100);
	EXPECT_GT(gondorAndWoodmenRandom, 0u);
	EXPECT_FALSE(WeaponCadenceRules::usesFixedPerPositionReloadCadence(true, 1, 0, 0, gondorAndWoodmenRandom, false));
	EXPECT_FALSE(WeaponCadenceRules::usesFixedPerPositionReloadCadence(true, 1, eliteDelay, eliteDelay, gondorAndWoodmenRandom, false));
	EXPECT_FALSE(WeaponCadenceRules::usesFixedPerPositionReloadCadence(true, 1, haldirDelay, haldirDelay, 0, false));
	EXPECT_FALSE(WeaponCadenceRules::usesFixedPerPositionReloadCadence(true, 1, 0, 0, 0, true));
}

TEST(WeaponCadenceRulesTest, PerPositionSkipsPreAttackOnlyWhenFirerAndTargetStayPut)
{
	EXPECT_FALSE(WeaponCadenceRules::sameAttackPosition(false, 0.0f, 0.0f, 0.0f, 0.0f, true, 75.0f, 0.0f, 75.0f, 0.0f));
	EXPECT_TRUE(WeaponCadenceRules::sameAttackPosition(true, 10.0f, 20.0f, 10.0f, 20.0f, true, 85.0f, 20.0f, 85.0f, 20.0f));
	EXPECT_FALSE(WeaponCadenceRules::sameAttackPosition(true, 10.0f, 20.0f, 15.0f, 20.0f, true, 85.0f, 20.0f, 85.0f, 20.0f));
	EXPECT_FALSE(WeaponCadenceRules::sameAttackPosition(true, 10.0f, 20.0f, 10.0f, 20.0f, true, 85.0f, 20.0f, 90.0f, 20.0f));
	EXPECT_TRUE(WeaponCadenceRules::sameAttackPosition(true, 10.0f, 20.0f, 10.0f, 20.0f, false, 0.0f, 0.0f, 99.0f, 99.0f));
}
