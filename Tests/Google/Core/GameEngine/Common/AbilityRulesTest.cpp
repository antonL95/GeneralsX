#include <gtest/gtest.h>

#include "Common/AbilityRules.h"

using namespace AbilityRules;

TEST(AbilityRules, MountedConditionsGateAbilities)
{
	EXPECT_TRUE(conditionsAllow(0, 0, 0));
	EXPECT_TRUE(conditionsAllow(ABILITY_CONDITION_MOUNTED, 0, ABILITY_CONDITION_MOUNTED));
	EXPECT_FALSE(conditionsAllow(ABILITY_CONDITION_MOUNTED, 0, 0));
	EXPECT_FALSE(conditionsAllow(0, ABILITY_CONDITION_MOUNTED, ABILITY_CONDITION_MOUNTED));
	EXPECT_TRUE(conditionsAllow(0, ABILITY_CONDITION_WEAPON_TOGGLE, ABILITY_CONDITION_MOUNTED));
}

TEST(AbilityRules, QueryAllNeedsEveryIncludedKind)
{
	QueryCandidate candidate;
	candidate.includeKinds = 2;
	candidate.includeKindsHit = 1;
	EXPECT_FALSE(queryIncludes(QueryMode::All, candidate));
	EXPECT_TRUE(queryIncludes(QueryMode::Any, candidate));
	candidate.includeKindsHit = 2;
	EXPECT_TRUE(queryIncludes(QueryMode::All, candidate));
}

TEST(AbilityRules, QueryWithoutIncludesMatchesEverythingButNone)
{
	QueryCandidate candidate;
	EXPECT_TRUE(queryIncludes(QueryMode::All, candidate));
	EXPECT_TRUE(queryIncludes(QueryMode::Any, candidate));
	EXPECT_FALSE(queryIncludes(QueryMode::None, candidate));
	candidate.excluded = true;
	EXPECT_FALSE(queryIncludes(QueryMode::All, candidate));
}

TEST(AbilityRules, QueryNamedObjectsOnlyMatchTheirNames)
{
	QueryCandidate candidate;
	candidate.hasIncludeNames = true;
	EXPECT_FALSE(queryIncludes(QueryMode::Any, candidate));
	EXPECT_FALSE(queryIncludes(QueryMode::None, candidate));
	candidate.nameIncluded = true;
	EXPECT_TRUE(queryIncludes(QueryMode::None, candidate));
	candidate.excluded = true;
	EXPECT_FALSE(queryIncludes(QueryMode::None, candidate));
}

TEST(AbilityRules, RelationFilterAlliesIncludesOwnUnits)
{
	RelationFilter allies;
	allies.allies = true;
	EXPECT_TRUE(relationAllows(allies, Relation::SamePlayer));
	EXPECT_TRUE(relationAllows(allies, Relation::Ally));
	EXPECT_FALSE(relationAllows(allies, Relation::Enemy));
	RelationFilter enemies;
	enemies.enemies = true;
	EXPECT_FALSE(relationAllows(enemies, Relation::Self));
	EXPECT_FALSE(relationAllows(enemies, Relation::Neutral));
	EXPECT_TRUE(relationAllows(RelationFilter(), Relation::Enemy));
}

TEST(AbilityRules, ConditionNamesFollowTheWeaponAndVariationIndex)
{
	EXPECT_EQ(specialWeaponCondition(1), "SPECIAL_WEAPON_ONE");
	EXPECT_EQ(specialWeaponCondition(5), "SPECIAL_WEAPON_FIVE");
	EXPECT_EQ(specialWeaponCondition(0), "");
	EXPECT_EQ(specialWeaponCondition(7), "");
	EXPECT_EQ(packingTypeCondition(2), "PACKING_TYPE_2");
	EXPECT_EQ(packingTypeCondition(0), "");
}

TEST(AbilityRules, PersistentAbilitiesRepeatOnlyUpToTheirCount)
{
	EXPECT_FALSE(repeatsTrigger(true, 1, 0));
	EXPECT_TRUE(repeatsTrigger(true, 1, 5));
	EXPECT_FALSE(repeatsTrigger(true, 5, 5));
	EXPECT_FALSE(repeatsTrigger(false, 1, 5));
}

TEST(AbilityRules, HealAmountIsAbsoluteOrAFractionOfMaxHealth)
{
	EXPECT_FLOAT_EQ(healAmount(2000.0f, 0.5f, true), 1000.0f);
	EXPECT_FLOAT_EQ(healAmount(2000.0f, 150.0f, false), 150.0f);
	EXPECT_FLOAT_EQ(healAmount(2000.0f, -1.0f, false), 0.0f);
}

TEST(AbilityRules, AutoAbilityRequiresStartsActiveOrToggle)
{
	EXPECT_FALSE(autoAbilityActive(false, 0));
	EXPECT_TRUE(autoAbilityActive(true, 0));
	EXPECT_TRUE(autoAbilityActive(false, 1));
	EXPECT_FALSE(autoAbilityActive(true, -1));
}

TEST(AbilityRules, AISpecialPowerReadyDependsOnModuleAndFactoryState)
{
	EXPECT_TRUE(aiSpecialPowerReady(true, true, true, false));
	EXPECT_FALSE(aiSpecialPowerReady(false, true, true, false));
	EXPECT_FALSE(aiSpecialPowerReady(true, false, true, false));
	EXPECT_FALSE(aiSpecialPowerReady(true, true, false, false));
	EXPECT_FALSE(aiSpecialPowerReady(true, true, true, true));
}

TEST(AbilityRules, MonitorSwapsTheCommandSetOnlyOnChange)
{
	EXPECT_EQ(monitorCommandSet(true, false), CommandSetChoice::UseToggle);
	EXPECT_EQ(monitorCommandSet(true, true), CommandSetChoice::Keep);
	EXPECT_EQ(monitorCommandSet(false, true), CommandSetChoice::Restore);
	EXPECT_EQ(monitorCommandSet(false, false), CommandSetChoice::Keep);
}

TEST(AbilityRules, MountOptionsGateButtons)
{
	EXPECT_TRUE(mountButtonAllowed(false, false, true));
	EXPECT_FALSE(mountButtonAllowed(false, true, true));
	EXPECT_TRUE(mountButtonAllowed(false, true, false));
	EXPECT_FALSE(mountButtonAllowed(true, false, false));
}

TEST(AbilityRules, MultiSelectPowerSourceIsTheLowestIdThatCarriesIt)
{
	EXPECT_EQ(multiSelectPowerSourceIndex({1060, 1059}, {true, true}), 1);
	EXPECT_EQ(multiSelectPowerSourceIndex({1059, 1060}, {true, true}), 0);
	EXPECT_EQ(multiSelectPowerSourceIndex({1059, 1060}, {false, true}), 1);
	EXPECT_EQ(multiSelectPowerSourceIndex({1059, 1060}, {false, false}), -1);
	EXPECT_EQ(multiSelectPowerSourceIndex({}, {}), -1);
	EXPECT_EQ(multiSelectPowerSourceIndex({54, 70, 69}, {false, true, true}), 2);
}

TEST(AbilityRules, ComputerPlayerFirstChecksTheSiegeToggleLongAfterBirth)
{
	EXPECT_EQ(64u, siegeToggleFirstCheckDelay(0));
	EXPECT_EQ(72u, siegeToggleFirstCheckDelay(SIEGE_TOGGLE_FIRST_CHECK_SPREAD));
}

TEST(AbilityRules, OnlyRangedSiegeTogglesSkipTheDifficultyRoll)
{
	int rolls = 0;
	auto easyFailure = [&] { ++rolls; return false; };
	EXPECT_TRUE(toggleActivated(true, false, 0.51f, easyFailure));
	EXPECT_FALSE(toggleActivated(true, false, 0.5f, easyFailure));
	EXPECT_EQ(0, rolls);
	EXPECT_FALSE(toggleActivated(true, true, 0.51f, easyFailure));
	EXPECT_FALSE(toggleActivated(false, false, 0.51f, easyFailure));
	EXPECT_EQ(2, rolls);
	EXPECT_EQ(32u, siegeToggleRetryDelay(0));
	EXPECT_EQ(40u, siegeToggleRetryDelay(SIEGE_TOGGLE_RETRY_SPREAD));
}

TEST(AbilityRules, ARangedKillerPowerNeedsAHeroBeyondAHundredAndWithinItsRange)
{
	const auto reaches = [](float distance, float range) { return inRangedKillerWindow(distance * distance, range); };
	EXPECT_FALSE(reaches(75.0f, 600.0f));
	EXPECT_FALSE(reaches(99.2f, 600.0f));
	EXPECT_FALSE(reaches(100.0f, 600.0f));
	EXPECT_TRUE(reaches(101.0f, 600.0f));
	EXPECT_TRUE(reaches(101.0f, 250.0f));
	EXPECT_TRUE(reaches(596.91f, 600.0f));
	EXPECT_FALSE(reaches(604.67f, 600.0f));
	EXPECT_FALSE(reaches(150.0f, 0.0f));
}

TEST(AbilityRules, ARangedKillerPowerPicksTheLowestShareOfHealthThenTheNearest)
{
	const auto picksFirst = [](RangedKillerTarget first, RangedKillerTarget second) {
		EXPECT_NE(preferredByRangedKiller(first, second), preferredByRangedKiller(second, first));
		return preferredByRangedKiller(first, second);
	};
	EXPECT_TRUE(picksFirst({2390.0f / 2800.0f, 153.4183f * 153.4183f, 55}, {1.0f, 151.3268f * 151.3268f, 54}));
	EXPECT_TRUE(picksFirst({1.0f, 153.245f * 153.245f, 67}, {1.0f, 155.2417f * 155.2417f, 66}));
	EXPECT_TRUE(picksFirst({1.0f, 130.0f * 130.0f, 67}, {1.0f, 190.0f * 190.0f, 66}));
	EXPECT_TRUE(picksFirst({1.0f, 130.0f * 130.0f, 58}, {1.0f, 190.0f * 190.0f, 59}));
	EXPECT_TRUE(picksFirst({1.0f, 155.2417f * 155.2417f, 58}, {1.0f, 155.2417f * 155.2417f, 59}));
}

TEST(AbilityRulesTest, AComputerHeroInAFightHoldsBackThrowsThatTakeLongToUnpack)
{
	const auto holds = [](unsigned milliseconds) { return holdsBackSlowThrow({true, true, false, milliseconds, true}); };
	EXPECT_FALSE(holdsBackSlowThrow({true, true, false, 2000, false}));
	EXPECT_TRUE(holds(1500));
	EXPECT_TRUE(holds(2000));
	EXPECT_FALSE(holds(1499));
	EXPECT_FALSE(holds(1200));
	EXPECT_FALSE(holds(0));
	EXPECT_FALSE(holdsBackSlowThrow({false, true, false, 1500, true}));
	EXPECT_FALSE(holdsBackSlowThrow({true, false, false, 1500, true}));
	EXPECT_FALSE(holdsBackSlowThrow({true, true, true, 1500, true}));
}
