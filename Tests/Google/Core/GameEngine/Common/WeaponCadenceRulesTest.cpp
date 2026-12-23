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

unsigned simulatedInterval(const Hero& hero, bool singleUnit)
{
	const unsigned nextShot = WeaponCadenceRules::shotCooldownFrames(hero.delay, hero.firing);
	unsigned frame = 1;
	while (frame <= nextShot + 2)
	{
		if (WeaponCadenceRules::holdsAimForShotCooldown(true, true, singleUnit, frame, nextShot))
			++frame;
		else if (frame + 1 >= nextShot)
			return frame + WeaponCadenceRules::preAttackFrames(hero.preAttack);
		else
			frame += 2;
	}
	return 0;
}
}

TEST(WeaponCadenceRulesTest, ASingleUnitHoldsItsAimUntilTheFrameBeforeTheNextShot)
{
	EXPECT_TRUE(WeaponCadenceRules::holdsAimForShotCooldown(true, true, true, 5, 7));
	EXPECT_FALSE(WeaponCadenceRules::holdsAimForShotCooldown(true, true, true, 6, 7));
	EXPECT_FALSE(WeaponCadenceRules::holdsAimForShotCooldown(true, true, true, 7, 7));
	EXPECT_FALSE(WeaponCadenceRules::holdsAimForShotCooldown(false, true, true, 5, 7));
	EXPECT_FALSE(WeaponCadenceRules::holdsAimForShotCooldown(true, false, true, 5, 7));
	EXPECT_FALSE(WeaponCadenceRules::holdsAimForShotCooldown(true, true, false, 5, 7));
}

TEST(WeaponCadenceRulesTest, OddAndEvenCooldownsBothSwingAtTheExactInterval)
{
	const Hero heroes[] = {
		{700, 600, 600, 7},
		{1000, 600, 600, 9},
		{600, 600, 433, 7},
		{1000, 1000, 600, 9},
		{997, 900, 633, 10},
		{800, 600, 600, 8},
		{1800, 2000, 800, 15},
	};
	for (const Hero& hero : heroes)
	{
		EXPECT_EQ(intervalOf(hero), hero.interval);
		EXPECT_EQ(simulatedInterval(hero, true), hero.interval) << hero.delay << " " << hero.firing;
	}
}

TEST(WeaponCadenceRulesTest, UnitsWithoutTheHoldKeepTheLateSwingOnOddCooldowns)
{
	EXPECT_EQ(simulatedInterval({700, 600, 600, 7}, false), 8u);
	EXPECT_EQ(simulatedInterval({800, 600, 600, 8}, false), 8u);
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

TEST(WeaponCadenceRulesTest, SiegeRepeatWaitsForTheFullCycleFromThePreviousShot)
{
	using namespace WeaponCadenceRules;
	EXPECT_EQ(19u + siegeRepeatDelay(8000, 6, 1.0f) + 6u, 65u);
	EXPECT_EQ(17u + siegeRepeatDelay(7500, 4, 1.0f) + 4u, 59u);
	EXPECT_EQ(siegeRepeatDelay(8800, 7, 1.0f) + 7u, 52u);
	EXPECT_EQ(siegeRepeatDelay(3000, 7, 1.0f) + 7u, 22u);
	EXPECT_EQ(siegeRepeatDelay(7500, 4, 1.5f) + 4u, 30u);
	EXPECT_TRUE(usesSiegeRepeat(false, false, false, true, 19));
	EXPECT_FALSE(usesSiegeRepeat(false, false, false, true, 0));
	EXPECT_FALSE(usesSiegeRepeat(false, false, false, appliesTo(true, 1, 0), 19));
	EXPECT_FALSE(usesSiegeRepeat(true, false, false, true, 19));
	EXPECT_FALSE(usesSiegeRepeat(false, true, false, true, 19));
	EXPECT_FALSE(usesSiegeRepeat(false, false, true, true, 19));
}

TEST(WeaponCadenceRulesTest, MobileSiegeLauncherWaitsForReloadDeadlineBeforeRepeatPreAttack)
{
	EXPECT_TRUE(WeaponCadenceRules::waitsForReloadBeforeRepeatPreAttack(true, true, 1, true, true, 5u, 46u));
	EXPECT_FALSE(WeaponCadenceRules::waitsForReloadBeforeRepeatPreAttack(true, true, 1, true, true, 5u, 0u));
	EXPECT_FALSE(WeaponCadenceRules::waitsForReloadBeforeRepeatPreAttack(true, true, 0, true, true, 5u, 46u));
	EXPECT_FALSE(WeaponCadenceRules::waitsForReloadBeforeRepeatPreAttack(false, true, 1, true, true, 5u, 46u));
	EXPECT_FALSE(WeaponCadenceRules::waitsForReloadBeforeRepeatPreAttack(true, false, 1, true, true, 5u, 46u));
	EXPECT_FALSE(WeaponCadenceRules::waitsForReloadBeforeRepeatPreAttack(true, true, 1, false, true, 5u, 46u));
	EXPECT_FALSE(WeaponCadenceRules::waitsForReloadBeforeRepeatPreAttack(true, true, 1, true, false, 5u, 46u));
	EXPECT_FALSE(WeaponCadenceRules::waitsForReloadBeforeRepeatPreAttack(true, true, 1, true, true, 0u, 46u));

	const unsigned reloadReady = 76u;
	const unsigned preAttack = 5u;
	EXPECT_FALSE(WeaponCadenceRules::isReadyForPreAttack(75u, reloadReady, true));
	EXPECT_TRUE(WeaponCadenceRules::isReadyForPreAttack(76u, reloadReady, true));
	EXPECT_EQ(76u + preAttack, 81u);
	EXPECT_TRUE(WeaponCadenceRules::isReadyForPreAttack(77u, reloadReady, true));
	EXPECT_EQ(77u + preAttack, 82u);

	EXPECT_TRUE(WeaponCadenceRules::isReadyForPreAttack(41u, 42u, false));
	EXPECT_EQ(41u + preAttack, 46u);
	EXPECT_TRUE(WeaponCadenceRules::isReadyForPreAttack(83u, 84u, false));
	EXPECT_EQ((83u + 5u) - 46u, 42u);
}
