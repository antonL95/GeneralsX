#include <vector>

#include <gtest/gtest.h>
#include <array>
#include <map>
#include <sstream>

#include "GameLogic/WeaponCadenceRules.h"
#include "Common/RotwkDuration.h"
#include "GameLogic/BuildingReachRules.h"
#include "GameLogic/CellReach.h"

namespace
{
unsigned firstStrikeAfterSpear(unsigned activeSet, float distance)
{
	const unsigned spearHit = 15;
	const unsigned fireUpdate = spearHit + 2;
	if (WeaponCadenceRules::canFinishAttack(1, activeSet))
		return fireUpdate;
	if (distance > 11.5f)
		return 0;
	return BuildingReachRules::hordeMemberFireStartFrame(fireUpdate + 1) +
		WeaponCadenceRules::preAttackFrames(500);
}

std::map<unsigned, unsigned> repeatGaps(unsigned earliestStart, unsigned windup, unsigned randomWindup)
{
	std::map<unsigned, unsigned> gaps;
	for (unsigned previous = 0; previous <= randomWindup; ++previous)
	{
		const unsigned shot = windup + previous;
		for (unsigned next = 0; next <= randomWindup; ++next)
			++gaps[BuildingReachRules::hordeMemberFireStartFrame(shot + earliestStart) + windup + next - shot];
	}
	return gaps;
}
}

TEST(WeaponCadenceRules, ReplacedMemberWeaponReleasesOnlyOutsideCellContact)
{
	int checks = 0;
	const auto releases = [&](unsigned active, float targetX, int dy) {
		return WeaponCadenceRules::releaseReplacedAttack(1, active, [&] {
			++checks;
			const CellReach::Footprint rider{34, 310 + dy, 1, false};
			const CellReach::Footprint victim{static_cast<int>(std::floor(targetX / 10 + 0.5f)), 310, 1, false};
			return !CellReach::memberMeleeContact(rider, victim, 11.5f, 10.0f, std::ceil);
		});
	};
	EXPECT_FALSE(releases(1, 304.9993f, 4));
	EXPECT_EQ(0, checks);
	EXPECT_FALSE(releases(2, 305.0f, 3));
	EXPECT_TRUE(releases(2, 304.9993f, 2));
	EXPECT_TRUE(releases(2, 305.0f, 4));
	EXPECT_EQ(3, checks);
}

TEST(WeaponCadenceRules, ReplacementCannotStrikeAtSpearDistance)
{
	EXPECT_EQ(0u, firstStrikeAfterSpear(2, 61.8f));
}

TEST(WeaponCadenceRules, ReplacementInReachPreparesItsOwnStrike)
{
	EXPECT_EQ(21u, firstStrikeAfterSpear(2, 10.0f));
}

TEST(WeaponCadenceRules, UnchangedReadyWeaponKeepsItsFireUpdate)
{
	EXPECT_EQ(17u, firstStrikeAfterSpear(1, 10.0f));
}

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

unsigned simulatedInterval(const Hero& hero, bool singleUnit, bool singleMelee = false)
{
	const unsigned nextShot = singleMelee ? WeaponCadenceRules::singleMeleeCooldownFrames(hero.delay, hero.firing) :
		WeaponCadenceRules::shotCooldownFrames(hero.delay, hero.firing);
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

TEST(WeaponCadenceRulesTest, RepeatedRankShotsAlignReloadsFromEitherPhase)
{
	struct Roll
	{
		unsigned minimum;
		unsigned maximum;
		unsigned even[3];
		unsigned odd[3];
	};
	const Roll rolls[] = {
		{800, 1200, {7, 7, 9}, {6, 6, 8}},
		{1300, 1700, {9, 9, 13}, {8, 8, 12}},
		{1500, 2000, {9, 13, 13}, {8, 12, 12}}
	};
	for (const auto& roll : rolls)
	{
		unsigned first = RotwkDuration::retailFrames(roll.minimum);
		ASSERT_EQ(first + 2, RotwkDuration::retailFrames(roll.maximum));
		for (unsigned i = 0; i < 3; ++i)
		{
			for (unsigned shot : {20u, 21u})
			{
				unsigned ready = shot + RotwkDuration::clipReloadFrames(first + i);
				for (unsigned enter : {ready - 1, ready})
				{
					unsigned wait = WeaponCadenceRules::rankRepeatWait(enter, ready, shot);
					EXPECT_EQ(enter + wait - shot, shot % 2 ? roll.odd[i] : roll.even[i]);
				}
			}
		}
	}
}

TEST(WeaponCadenceRulesTest, ARankKeepsTheTwoFrameStepsBetweenItsFirstShots)
{
	const auto next = [](unsigned shot, unsigned reload) {
		return shot + reload - 1 + WeaponCadenceRules::rankRepeatWait(shot + reload - 1, shot + reload, shot);
	};
	const unsigned reload = RotwkDuration::clipReloadFrames(RotwkDuration::retailFrames(1500));
	EXPECT_EQ(next(23, reload), 31u);
	EXPECT_EQ(next(24, reload), 33u);
	EXPECT_EQ(next(27, reload), 35u);
	EXPECT_EQ(next(28, reload), 37u);
}

TEST(WeaponCadenceRulesTest, RankRepeatRequiresAnUnchangedDirectShot)
{
	WeaponCadenceRules::RankRepeat repeat{};
	repeat.rangedMember = true;
	repeat.perPosition = true;
	repeat.autoReload = true;
	repeat.clipSize = 1;
	repeat.variableReload = true;
	repeat.sameTarget = true;
	repeat.hasPrevious = true;
	repeat.rate = 1.0f;
	EXPECT_TRUE(repeat.applies());
	auto changed = repeat;
	changed.sameTarget = false;
	EXPECT_FALSE(changed.applies());
	changed = repeat;
	changed.hasPrevious = false;
	EXPECT_FALSE(changed.applies());
	changed = repeat;
	changed.dx = 0.0001f;
	EXPECT_FALSE(changed.applies());
	changed = repeat;
	changed.dy = -1.0f;
	EXPECT_FALSE(changed.applies());
	changed = repeat;
	changed.moving = true;
	EXPECT_FALSE(changed.applies());
	changed = repeat;
	changed.idleReload = 1;
	EXPECT_FALSE(changed.applies());
	changed = repeat;
	changed.hero = true;
	EXPECT_FALSE(changed.applies());
	changed.rangedMember = false;
	EXPECT_FALSE(changed.applies());
	changed = repeat;
	changed.sharedReload = true;
	EXPECT_FALSE(changed.applies());
	changed = repeat;
	changed.rate = 1.5f;
	EXPECT_FALSE(changed.applies());
	changed = repeat;
	changed.variableReload = false;
	EXPECT_FALSE(changed.applies());
	changed = repeat;
	changed.clipSize = 2;
	EXPECT_FALSE(changed.applies());
	changed = repeat;
	changed.autoReload = false;
	EXPECT_FALSE(changed.applies());
	changed = repeat;
	changed.perPosition = false;
	EXPECT_FALSE(changed.applies());
}

TEST(WeaponCadenceRulesTest, AShotOfARankBowWithIdleReloadStartsEveryOtherClip)
{
	WeaponCadenceRules::RankRepeat repeat{};
	repeat.rangedMember = true;
	repeat.perPosition = true;
	repeat.autoReload = true;
	repeat.clipSize = 1;
	repeat.variableReload = true;
	repeat.idleReload = 1;
	EXPECT_TRUE(repeat.reloadsEveryClip());
	auto changed = repeat;
	changed.idleReload = 0;
	EXPECT_FALSE(changed.reloadsEveryClip());
	changed = repeat;
	changed.hero = true;
	EXPECT_FALSE(changed.reloadsEveryClip());
	changed = repeat;
	changed.rangedMember = false;
	EXPECT_FALSE(changed.reloadsEveryClip());
	changed = repeat;
	changed.sharedReload = true;
	EXPECT_FALSE(changed.reloadsEveryClip());
	EXPECT_TRUE(WeaponCadenceRules::startsReloadWithRankShot(false, {1, 10, true}));
	EXPECT_FALSE(WeaponCadenceRules::startsReloadWithRankShot(true, {1, 10, true}));
	EXPECT_FALSE(WeaponCadenceRules::startsReloadWithRankShot(false, {0, 10, true}));
	EXPECT_FALSE(WeaponCadenceRules::startsReloadWithRankShot(false, {1, 0, true}));
}

TEST(WeaponCadenceRulesTest, ARankBowBesideALoadedWeaponIsLookedAtEverySecondFrame)
{
	const std::array<std::array<unsigned, 2>, 7> looks{{{4, 3}, {5, 3}, {6, 7}, {7, 7}, {8, 7}, {9, 9}, {10, 9}}};
	for (const auto& [reload, look] : looks)
	{
		EXPECT_EQ(WeaponCadenceRules::rankBowLook(reload, reload, true), look) << reload;
		EXPECT_EQ(WeaponCadenceRules::rankBowLook(RotwkDuration::clipReloadFrames(reload), 3, true), look) << reload;
	}
}

TEST(WeaponCadenceRulesTest, ARankBowWithoutALoadedWeaponWaitsOnTheShortestClip)
{
	const std::array<std::array<unsigned, 3>, 14> looks{{{5, 5, 5}, {5, 6, 5}, {6, 5, 7}, {6, 6, 8}, {8, 5, 7}, {8, 8, 8},
		{8, 10, 8}, {9, 5, 9}, {9, 6, 10}, {9, 8, 10}, {9, 9, 9}, {10, 5, 9}, {10, 8, 10}, {10, 10, 9}}};
	for (const auto& [reload, other, look] : looks)
	{
		const unsigned shortest = std::min(reload, other);
		EXPECT_EQ(WeaponCadenceRules::rankBowLook(reload, shortest, false), look) << reload << ' ' << other;
		EXPECT_EQ(WeaponCadenceRules::rankBowLook(RotwkDuration::clipReloadFrames(reload),
			RotwkDuration::clipReloadFrames(shortest), false), look) << reload << ' ' << other;
	}
}

TEST(WeaponCadenceRulesTest, ARankBowFiresThreeFramesAfterItsLook)
{
	const unsigned shot = 40;
	unsigned frame = shot + 1;
	while (WeaponCadenceRules::holdsRankBow(frame, shot, 7))
		++frame;
	EXPECT_EQ(frame + WeaponCadenceRules::STATE_CHANGE_FRAMES, shot + 10);
}

TEST(WeaponCadenceRulesTest, OnlyARankBowWithIdleReloadRepeatsByItsLook)
{
	WeaponCadenceRules::RankRepeat repeat{};
	repeat.rangedMember = true;
	repeat.perPosition = true;
	repeat.autoReload = true;
	repeat.clipSize = 1;
	repeat.variableReload = true;
	repeat.idleReload = 1;
	repeat.sameTarget = true;
	repeat.hasPrevious = true;
	EXPECT_TRUE(repeat.repeatsByLook());
	EXPECT_FALSE(repeat.applies());
	auto changed = repeat;
	changed.idleReload = 0;
	EXPECT_FALSE(changed.repeatsByLook());
	EXPECT_TRUE(changed.applies());
	changed = repeat;
	changed.sameTarget = false;
	EXPECT_FALSE(changed.repeatsByLook());
	changed = repeat;
	changed.moving = true;
	EXPECT_FALSE(changed.repeatsByLook());
	changed = repeat;
	changed.dx = 0.5f;
	EXPECT_FALSE(changed.repeatsByLook());
	changed = repeat;
	changed.rate = 1.5f;
	EXPECT_FALSE(changed.repeatsByLook());
}

TEST(WeaponCadenceRulesTest, TheWindUpWithoutALoadedWeaponTakesAThirdFrameInARecordedShare)
{
	using WeaponCadenceRules::longRankWindUpPercent;
	EXPECT_EQ(longRankWindUpPercent(5, false), 6);
	EXPECT_EQ(longRankWindUpPercent(7, false), 0);
	EXPECT_EQ(longRankWindUpPercent(8, false), 25);
	EXPECT_EQ(longRankWindUpPercent(9, false), 20);
	EXPECT_EQ(longRankWindUpPercent(10, false), 75);
	EXPECT_EQ(longRankWindUpPercent(5, true), 6);
	EXPECT_EQ(longRankWindUpPercent(8, true), 100);
	EXPECT_EQ(longRankWindUpPercent(9, true), 0);
}

TEST(WeaponCadenceRulesTest, ANewbornRankBowBesideALoadedWeaponStartsAtItsFirstEvenLook)
{
	const std::array<std::array<unsigned, 2>, 7> looks{{{4, 4}, {5, 4}, {6, 6}, {7, 6}, {8, 6}, {9, 10}, {10, 10}}};
	const unsigned birth = 11;
	for (const auto& [reload, look] : looks)
	{
		EXPECT_TRUE(WeaponCadenceRules::holdsNewbornRankBow(birth + look, birth, reload)) << reload;
		EXPECT_FALSE(WeaponCadenceRules::holdsNewbornRankBow(birth + look + 1, birth, reload)) << reload;
	}
}

TEST(WeaponCadenceRulesTest, AWeaponIsLoadedAtBirthWithoutAClipOrWithInstantLoad)
{
	EXPECT_TRUE(WeaponCadenceRules::isLoadedAtBirth(0, 10, false));
	EXPECT_TRUE(WeaponCadenceRules::isLoadedAtBirth(1, 0, false));
	EXPECT_TRUE(WeaponCadenceRules::isLoadedAtBirth(1, 10, true));
	EXPECT_FALSE(WeaponCadenceRules::isLoadedAtBirth(1, 10, false));
}

TEST(WeaponCadenceRulesTest, RankRepeatResumesFromSavedClipAndPreAttackDeadlines)
{
	const unsigned ready = 29;
	const unsigned enter = 28;
	const unsigned end = enter + WeaponCadenceRules::rankRepeatWait(enter, ready, 21);
	std::stringstream saved;
	saved << ready << ' ' << end;
	unsigned loadedReady = 0;
	unsigned loadedEnd = 0;
	ASSERT_TRUE(saved >> loadedReady >> loadedEnd);
	EXPECT_EQ(loadedReady, 29u);
	EXPECT_EQ(loadedEnd, 31u);
	EXPECT_LT(30u, loadedEnd);
	EXPECT_EQ(loadedEnd, end);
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

TEST(WeaponCadenceRulesTest, ASingleMeleeUnitLooksForItsNextSwingEveryTwoFramesAfterTheBlow)
{
	const Hero measured[] = {
		{800, 500, 500, 7},
		{997, 900, 633, 10},
		{2200, 1200, 800, 15},
		{2100, 1800, 700, 16},
		{800, 800, 500, 8},
		{1000, 1000, 567, 9},
		{1000, 1000, 500, 9},
		{1400, 900, 600, 11},
		{1500, 900, 1300, 15},
		{1750, 1350, 1000, 15},
		{700, 600, 600, 7},
		{1000, 600, 600, 9},
		{600, 600, 433, 7},
	};
	for (const Hero& unit : measured)
		EXPECT_EQ(simulatedInterval(unit, true, true), unit.interval) << unit.delay << " " << unit.firing;
}

TEST(WeaponCadenceRulesTest, MonstersSwingAtTheirMeasuredIntervals)
{
	using namespace WeaponCadenceRules;
	const std::pair<const char*, Hero> measured[] = {
		{"Castellan", {997, 900, 633, 10}},
		{"Attack Troll swing", {1000, 1000, 500, 9}},
		{"Mountain Troll punch", {1000, 1000, 500, 9}},
		{"Mountain Troll bash", {1400, 900, 600, 11}},
		{"Snow Troll Despoiler", {1500, 900, 1300, 15}},
		{"Drummer Troll", {2200, 1200, 800, 15}},
		{"Fire Drake tail", {2100, 1800, 700, 16}},
	};
	const RepeatingUnit monster{.monster = true};
	const RepeatingBlow blow{true, true, true, true, false};
	for (const auto& [name, unit] : measured)
		EXPECT_EQ(simulatedInterval(unit, holdsBetweenShots(monster, blow), repeatsSingleMelee(monster, blow)),
			unit.interval) << name;
}

TEST(WeaponCadenceRulesTest, OnlyOrderedFixedBlowsOfSingleUnitsUseTheMeleeRepeat)
{
	using namespace WeaponCadenceRules;
	const RepeatingBlow blow{true, true, true, true, false};
	EXPECT_TRUE(repeatsSingleMelee({}, blow));
	EXPECT_FALSE(repeatsSingleMelee({.horde = true}, blow));
	EXPECT_FALSE(repeatsSingleMelee({.member = true}, blow));
	EXPECT_FALSE(repeatsSingleMelee({.structure = true}, blow));
	EXPECT_FALSE(repeatsSingleMelee({.siegeRepeat = true}, blow));
	EXPECT_FALSE(repeatsSingleMelee({}, {false, true, true, true, false}));
	EXPECT_FALSE(repeatsSingleMelee({}, {true, false, true, true, false}));
	EXPECT_FALSE(repeatsSingleMelee({}, {true, true, false, true, false}));
	EXPECT_FALSE(repeatsSingleMelee({}, {true, true, true, false, false}));
	EXPECT_FALSE(repeatsSingleMelee({}, {true, true, true, true, true}));
	EXPECT_FALSE(holdsBetweenShots({.monster = true}, {true, false, true, true, false}));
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

TEST(WeaponCadenceRulesTest, HordeMemberRepeatsAfterTheEarliestStartOfTheOriginal)
{
	using WeaponCadenceRules::memberShotCooldownFrames;
	EXPECT_EQ(11u, memberShotCooldownFrames(false, 1600, 900));
	EXPECT_EQ(14u, memberShotCooldownFrames(false, 2280, 2400));
	EXPECT_EQ(10u, memberShotCooldownFrames(false, 1000, 1500));
	EXPECT_EQ(11u, memberShotCooldownFrames(true, 2000, 1333));
	EXPECT_EQ(6u, memberShotCooldownFrames(true, 1000, 633));
	EXPECT_EQ(7u, memberShotCooldownFrames(true, 1000, 1000));
}

TEST(WeaponCadenceRulesTest, HordeMemberRepeatGapsMatchTheOriginal)
{
	using Gaps = std::map<unsigned, unsigned>;
	const auto gaps = [](bool melee, unsigned delayMsecs, unsigned firingMsecs, unsigned windup, unsigned randomWindup) {
		return repeatGaps(WeaponCadenceRules::memberShotCooldownFrames(melee, delayMsecs, firingMsecs) -
			WeaponCadenceRules::PRE_ATTACK_HEAD_START, windup, randomWindup);
	};
	EXPECT_EQ(gaps(false, 1600, 900, 5, 0), (Gaps{{16, 1}}));
	EXPECT_EQ(gaps(false, 2280, 2400, 4, 0), (Gaps{{18, 1}}));
	EXPECT_EQ(gaps(false, 1000, 1500, 3, 1), (Gaps{{12, 1}, {13, 2}, {14, 1}}));
	EXPECT_EQ(gaps(true, 2000, 1333, 4, 0), (Gaps{{14, 1}}));
	EXPECT_EQ(gaps(true, 1000, 633, 3, 0), (Gaps{{8, 1}}));
	EXPECT_EQ(gaps(true, 1200, 700, 3, 0), (Gaps{{10, 1}}));
}

TEST(WeaponCadenceRulesTest, HordeMemberClipRepeatGapsMatchTheOriginal)
{
	using Gaps = std::map<unsigned, unsigned>;
	const auto gaps = [](unsigned reloadMsecs, unsigned windup, unsigned randomWindup) {
		const unsigned reload = RotwkDuration::clipReloadFrames(WeaponCadenceRules::preAttackFrames(reloadMsecs), false);
		return repeatGaps(WeaponCadenceRules::memberClipReloadFrames(reload), windup, randomWindup);
	};
	EXPECT_EQ(gaps(0, 5, 2), (Gaps{{7, 1}, {8, 3}, {9, 3}, {10, 2}}));
	EXPECT_EQ(gaps(1600, 4, 1), (Gaps{{10, 1}, {11, 2}, {12, 1}}));
	EXPECT_EQ(gaps(2600, 5, 0), (Gaps{{18, 1}}));
	EXPECT_EQ(gaps(1500, 4, 0), (Gaps{{10, 1}}));
}

TEST(WeaponCadenceRulesTest, OnlyContainedNonHeroMembersUseMemberCadence)
{
	EXPECT_TRUE(WeaponCadenceRules::usesMemberCadence(false, false, true));
	EXPECT_FALSE(WeaponCadenceRules::usesMemberCadence(true, false, true));
	EXPECT_FALSE(WeaponCadenceRules::usesMemberCadence(false, true, true));
	EXPECT_FALSE(WeaponCadenceRules::usesMemberCadence(false, false, false));
	EXPECT_TRUE(WeaponCadenceRules::appliesToMemberClip(true, 1, true));
	EXPECT_FALSE(WeaponCadenceRules::appliesToMemberClip(false, 1, true));
	EXPECT_FALSE(WeaponCadenceRules::appliesToMemberClip(true, 0, true));
	EXPECT_FALSE(WeaponCadenceRules::appliesToMemberClip(true, 1, false));
}

TEST(WeaponCadenceRules, OnlyAttackStatesUseMemberTimers)
{
	using namespace WeaponCadenceRules;
	EXPECT_TRUE(usesMemberTimers(FireOrigin::Attack, true));
	EXPECT_FALSE(usesMemberTimers(FireOrigin::Attack, false));
	EXPECT_FALSE(usesMemberTimers(FireOrigin::Triggered, true));
	EXPECT_FALSE(usesMemberTimers(FireOrigin::Timed, true));
}

TEST(WeaponCadenceRules, TimedPayloadsRepeatWithoutAnAttackState)
{
	using namespace WeaponCadenceRules;
	EXPECT_EQ(1u, timedRepeatFrames(0));
	EXPECT_EQ(1u, timedRepeatFrames(10));
	EXPECT_EQ(1u, timedRepeatFrames(200));
	EXPECT_EQ(2u, timedRepeatFrames(300));
	EXPECT_EQ(3u, timedRepeatFrames(500));
	EXPECT_EQ(10u, timedRepeatFrames(2000));
	EXPECT_EQ(30u, timedRepeatFrames(6000));
}

TEST(WeaponCadenceRules, FirstReloadOfAHoldingWeaponHasTheRoundedLength)
{
	using namespace WeaponCadenceRules;
	const auto first = [](unsigned msecs, bool holds) {
		return RotwkDuration::clipReloadFrames(RotwkDuration::retailFrames(msecs), usesInitialReloadLength(holds, 0));
	};
	EXPECT_EQ(15u, first(3000, true));
	EXPECT_EQ(9u, first(2000, true));
	EXPECT_EQ(21u, first(4250, true));
	EXPECT_EQ(10u, first(2000, false));
	EXPECT_EQ(22u, first(4250, false));
	EXPECT_FALSE(usesInitialReloadLength(false, 40));
	EXPECT_FALSE(usesInitialReloadLength(true, 40));
}

TEST(WeaponCadenceRules, AHoldingWeaponHoldsFromItsFirstReloadUntilItCanFire)
{
	using namespace WeaponCadenceRules;
	EXPECT_TRUE(holdsForReload(true, true, 11, 26));
	EXPECT_TRUE(holdsForReload(true, true, 25, 26));
	EXPECT_FALSE(holdsForReload(true, true, 26, 26));
	EXPECT_FALSE(holdsForReload(true, false, 11, 26));
	EXPECT_FALSE(holdsForReload(false, true, 11, 26));
}

TEST(WeaponCadenceRulesTest, IdleReloadHoldsThroughTheDeadlineAndRestartsEvenForOneShotClips)
{
	using namespace WeaponCadenceRules;
	EXPECT_FALSE(timedIdleReload(0));
	EXPECT_FALSE(timedIdleReload(1));
	for (unsigned idle : {8u, 9u, 10u})
	{
		EXPECT_TRUE(timedIdleReload(idle));
		EXPECT_TRUE(holdsForIdleReload(true, 36, idle, 36 + idle - 1));
		EXPECT_TRUE(holdsForIdleReload(true, 36, idle, 36 + idle));
		EXPECT_FALSE(holdsForIdleReload(true, 36, idle, 37 + idle));
	}
	EXPECT_FALSE(holdsForIdleReload(false, 36, 10, 40));
	EXPECT_FALSE(holdsForIdleReload(true, 0, 10, 1));
	EXPECT_FALSE(holdsForIdleReload(true, 36, 1, 37));
}

TEST(WeaponCadenceRulesTest, RepeatWindupStartsOneFrameAfterTimedIdleReload)
{
	using namespace WeaponCadenceRules;
	for (auto [shot, idle, reload, windup, gap] : {std::array<unsigned, 5>{47, 10, 15, 11, 37},
		{36, 9, 9, 6, 25}, {32, 8, 9, 7, 25}})
	{
		const auto ready = shot + idle + reload;
		EXPECT_TRUE(waitForIdleReloadAim(shot, idle, ready - 1, ready));
		EXPECT_TRUE(waitForIdleReloadAim(shot, idle, ready, ready));
		EXPECT_FALSE(waitForIdleReloadAim(shot, idle, shot + gap - windup, ready));
	}
	EXPECT_FALSE(waitForIdleReloadAim(0, 10, 15, 15));
	EXPECT_FALSE(waitForIdleReloadAim(32, 1, 41, 41));
}

TEST(WeaponCadenceRules, SelectionKeepsOnlyTheCurrentHoldingWeapon)
{
	using namespace WeaponCadenceRules;
	struct Weapon
	{
		bool holds;
		unsigned shot;
		bool isHoldingMovementForReload(unsigned frame) const
		{
			return holdsForIdleReload(holds, shot, 10, frame) ||
				holdsForReload(holds, frame >= shot + 10 || !shot, frame, shot + (shot ? 25 : 15));
		}
	};
	Weapon first{true, 0}, thrown{true, 48}, fists{false, 0};
	EXPECT_TRUE(keepWeaponForReload(&first, 14));
	EXPECT_FALSE(keepWeaponForReload(&first, 15));
	EXPECT_TRUE(keepWeaponForReload(&thrown, 49));
	EXPECT_TRUE(keepWeaponForReload(&thrown, 58));
	EXPECT_TRUE(keepWeaponForReload(&thrown, 72));
	EXPECT_FALSE(keepWeaponForReload(&thrown, 73));
	EXPECT_FALSE(keepWeaponForReload(&fists, 1));
	EXPECT_FALSE(keepWeaponForReload<Weapon>(nullptr, 1));
}

TEST(WeaponCadenceRules, RankBowWaitsForANewReloadAfterChangingToASetWithALoadedWeapon)
{
	using namespace WeaponCadenceRules;
	for (const unsigned sinceShot : {1u, 5u})
	{
		EXPECT_EQ(changedRankBowWait(6, sinceShot, true), 7u);
		EXPECT_EQ(changedRankBowWait(9, sinceShot, true), 9u);
	}
	for (const unsigned sinceShot : {2u, 3u, 4u, 6u, 7u, 8u, 9u, 10u})
	{
		EXPECT_EQ(changedRankBowWait(6, sinceShot, true), 6u);
		EXPECT_EQ(changedRankBowWait(9, sinceShot, true), 10u);
	}
}

TEST(WeaponCadenceRules, RankBowWaitsForANewReloadAfterChangingToASetWithoutALoadedWeapon)
{
	using namespace WeaponCadenceRules;
	for (const unsigned sinceShot : {1u, 3u, 5u, 7u, 9u})
	{
		EXPECT_EQ(changedRankBowWait(6, sinceShot, false), 8u);
		EXPECT_EQ(changedRankBowWait(9, sinceShot, false), 10u);
	}
	for (const unsigned sinceShot : {2u, 4u, 6u, 8u})
	{
		EXPECT_EQ(changedRankBowWait(6, sinceShot, false), 6u);
		EXPECT_EQ(changedRankBowWait(9, sinceShot, false), 10u);
	}
}

TEST(WeaponCadenceRules, IdleReloadKnowsTheSlotOfTheRankBowThatFired)
{
	WeaponCadenceRules::IdleReload reload;
	EXPECT_EQ(reload.rankBowSlot, WeaponCadenceRules::IdleReload::NO_SLOT);
	reload.schedule(101, 2, true);
	EXPECT_EQ(reload.frame, 101u);
	EXPECT_EQ(reload.rankBowSlot, 2);
	reload.schedule(130, 1, false);
	EXPECT_EQ(reload.frame, 130u);
	EXPECT_EQ(reload.rankBowSlot, WeaponCadenceRules::IdleReload::NO_SLOT);
}

TEST(WeaponCadenceRules, PendingIdleReloadSurvivesASave)
{
	struct Stream
	{
		std::vector<long> values;
		std::size_t next = 0;
		bool loading = false;
		void xferUnsignedInt(unsigned* value) { loading ? void(*value = static_cast<unsigned>(values.at(next++))) : values.push_back(*value); }
		void xferInt(int* value) { loading ? void(*value = static_cast<int>(values.at(next++))) : values.push_back(*value); }
	};
	WeaponCadenceRules::IdleReload saved;
	saved.schedule(101, 2, true);
	Stream stream;
	saved.transfer(stream);
	stream.loading = true;
	WeaponCadenceRules::IdleReload loaded;
	loaded.transfer(stream);
	EXPECT_EQ(loaded.frame, 101u);
	EXPECT_EQ(loaded.rankBowSlot, 2);
}

TEST(WeaponCadenceRules, RankShotLeavesClipsAloneThatDoNotReloadByThemselves)
{
	using namespace WeaponCadenceRules;
	const CompanionClip bow{1, 10, true};
	EXPECT_TRUE(startsReloadWithRankShot(false, bow));
	CompanionClip noReload = bow;
	noReload.reloadsItself = false;
	EXPECT_FALSE(startsReloadWithRankShot(false, noReload));
	CompanionClip held = bow;
	held.held = true;
	EXPECT_FALSE(startsReloadWithRankShot(false, held));
	CompanionClip sword = bow;
	sword.melee = true;
	EXPECT_FALSE(startsReloadWithRankShot(false, sword));
}

TEST(WeaponCadenceRules, RankBowForgetsItsShotWhenEitherSetSharesTheReload)
{
	using namespace WeaponCadenceRules;
	const SetChange change{true, 100, true};
	EXPECT_TRUE(remembersShot(change));
	SetChange toShared = change;
	toShared.sharedAfter = true;
	EXPECT_FALSE(remembersShot(toShared));
	SetChange fromShared = change;
	fromShared.sharedBefore = true;
	EXPECT_FALSE(remembersShot(fromShared));
	SetChange instant = change;
	instant.loadsAtOnce = true;
	EXPECT_FALSE(remembersShot(instant));
}

TEST(WeaponCadenceRules, RememberedRankBowLoadsLikeAfterAnOrdinaryShotUnderARateBonus)
{
	struct Bow
	{
		unsigned lastShot = 0;
		unsigned reload = 0;
		void rememberShotOf(const Bow& replaced) { lastShot = replaced.lastShot; }
		void load(unsigned roll) { reload = RotwkDuration::clipReloadFrames(roll, lastShot == 0) / 2; }
	};
	Bow fired{100};
	fired.load(10);
	EXPECT_EQ(fired.reload, 4u);
	Bow changed;
	WeaponCadenceRules::loadAfterSetChange(changed, &fired, [](Bow& bow) { bow.load(10); });
	EXPECT_EQ(changed.reload, fired.reload);
	Bow unused;
	WeaponCadenceRules::loadAfterSetChange<Bow>(unused, nullptr, [](Bow& bow) { bow.load(10); });
	EXPECT_EQ(unused.reload, 5u);
}
