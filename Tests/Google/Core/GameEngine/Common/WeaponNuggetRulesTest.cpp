#include <cmath>

#include <gtest/gtest.h>

#include "GameLogic/WeaponNuggetRules.h"

namespace
{
WeaponNuggetRules::FilterFacts facts()
{
	return {};
}
}

TEST(WeaponNuggetRulesTest, AFilteredDamageFieldCountsWithoutAskingAboutAMissingVictim)
{
	using WeaponNuggetRules::nuggetAffects;
	const bool filtered = true;
	const int* const nobody = nullptr;
	const int victim = 1;
	int asked = 0;
	const auto rejects = [&](const int* target) { asked += *target; return false; };
	const auto accepts = [&](const int* target) { asked += *target; return true; };
	EXPECT_TRUE(nuggetAffects(filtered, nobody, rejects));
	EXPECT_TRUE(nuggetAffects(!filtered, &victim, rejects));
	EXPECT_EQ(0, asked);
	EXPECT_FALSE(nuggetAffects(filtered, &victim, rejects));
	EXPECT_TRUE(nuggetAffects(filtered, &victim, accepts));
	EXPECT_EQ(2, asked);
}

TEST(WeaponNuggetRulesTest, OnlyImmediateMeleeCanPlaceAnAuraAtItsSender)
{
	using WeaponNuggetRules::directMeleeCreation;
	EXPECT_TRUE(directMeleeCreation(true, true, false, false, 0));
	EXPECT_FALSE(directMeleeCreation(false, true, false, false, 0));
	EXPECT_FALSE(directMeleeCreation(true, false, false, false, 0));
	EXPECT_FALSE(directMeleeCreation(true, true, false, false, 1));
}

TEST(WeaponNuggetRulesTest, OnlyABlowAimedAtAUnitStrikesItAtOnce)
{
	EXPECT_TRUE(WeaponNuggetRules::strikesUnitAtOnce(0.0f, true));
	EXPECT_FALSE(WeaponNuggetRules::strikesUnitAtOnce(0.0f, false));
	EXPECT_FALSE(WeaponNuggetRules::strikesUnitAtOnce(1.0f, true));
}

TEST(WeaponNuggetRulesTest, UnitThatCanBeThrownStrikesDirectlyWhileItIsNotFlying)
{
	const bool projectileKind = false;
	EXPECT_TRUE(WeaponNuggetRules::directMeleeCreation(true, true, projectileKind, false, 0));
	EXPECT_FALSE(WeaponNuggetRules::directMeleeCreation(true, true, projectileKind, true, 0));
	EXPECT_FALSE(WeaponNuggetRules::directMeleeCreation(true, true, true, false, 0));
}

namespace
{
struct Place
{
	float x;
	float y;
	float z;
};
}

TEST(WeaponNuggetRulesTest, MeleeBlowCreatesItsObjectWhereTheAttackerStoodAtTheBlow)
{
	Place attacker{304.9f, 3068.7f, 12.0f};
	const Place victim{304.9f, 3100.8f, 10.0f};
	const Place created = WeaponNuggetRules::creationPlace(true, attacker, victim);
	attacker.x += 5.0f;
	EXPECT_FLOAT_EQ(created.x, 304.9f);
	EXPECT_FLOAT_EQ(created.y, 3068.7f);
	EXPECT_FLOAT_EQ(created.z, 12.0f);
}

TEST(WeaponNuggetRulesTest, MeleeBlowBetweenWallAndGroundCreatesItsObjectAtTheAttackersHeight)
{
	const Place onWall{300.0f, 3070.0f, 50.0f};
	const Place onGround{300.0f, 3090.0f, 10.0f};
	EXPECT_FLOAT_EQ(WeaponNuggetRules::creationPlace(true, onWall, onGround).z, 50.0f);
	EXPECT_FLOAT_EQ(WeaponNuggetRules::creationPlace(true, onGround, onWall).z, 10.0f);
	EXPECT_FLOAT_EQ(WeaponNuggetRules::creationPlace(false, onWall, onGround).z, 10.0f);
}

TEST(WeaponNuggetRulesTest, ProjectileCreatesItsObjectAtTheImpact)
{
	const Place impact{304.9f, 3100.8f, 10.0f};
	const Place created = WeaponNuggetRules::creationPlace(false, Place{304.9f, 3068.7f, 12.0f}, impact);
	EXPECT_FLOAT_EQ(created.x, impact.x);
	EXPECT_FLOAT_EQ(created.y, impact.y);
	EXPECT_FLOAT_EQ(created.z, impact.z);
}

TEST(WeaponNuggetRulesTest, NoneWithKindsMatchesOnlyThoseKinds)
{
	auto hero = facts();
	hero.ruleNone = true;
	hero.hasIncludedKinds = true;
	hero.includedByKind = true;
	EXPECT_TRUE(WeaponNuggetRules::filterMatches(hero));

	auto infantry = hero;
	infantry.includedByKind = false;
	EXPECT_FALSE(WeaponNuggetRules::filterMatches(infantry));

	auto nothing = facts();
	nothing.ruleNone = true;
	EXPECT_FALSE(WeaponNuggetRules::filterMatches(nothing));
}

TEST(WeaponNuggetRulesTest, AllMatchesEverythingNotExcluded)
{
	auto all = facts();
	all.ruleAll = true;
	EXPECT_TRUE(WeaponNuggetRules::filterMatches(all));

	auto machine = all;
	machine.excludedByKind = true;
	EXPECT_FALSE(WeaponNuggetRules::filterMatches(machine));

	auto named = all;
	named.excludedByName = true;
	EXPECT_FALSE(WeaponNuggetRules::filterMatches(named));
}

TEST(WeaponNuggetRulesTest, NamesWinOverKinds)
{
	auto carrion = facts();
	carrion.hasIncludedKinds = true;
	carrion.excludedByKind = true;
	carrion.includedByName = true;
	EXPECT_TRUE(WeaponNuggetRules::filterMatches(carrion));

	auto sauron = facts();
	sauron.hasIncludedKinds = true;
	sauron.includedByKind = true;
	sauron.excludedByName = true;
	EXPECT_FALSE(WeaponNuggetRules::filterMatches(sauron));

	auto onlyNames = facts();
	onlyNames.ruleNone = true;
	onlyNames.hasIncludedNames = true;
	EXPECT_FALSE(WeaponNuggetRules::filterMatches(onlyNames));
}

TEST(WeaponNuggetRulesTest, RelationshipsRestrictTheMatch)
{
	auto allies = facts();
	allies.ruleAll = true;
	allies.wantsAllies = true;
	allies.isAlly = true;
	EXPECT_TRUE(WeaponNuggetRules::filterMatches(allies));

	auto enemy = allies;
	enemy.isAlly = false;
	enemy.isEnemy = true;
	EXPECT_FALSE(WeaponNuggetRules::filterMatches(enemy));

	auto either = enemy;
	either.wantsEnemies = true;
	EXPECT_TRUE(WeaponNuggetRules::filterMatches(either));

	auto anyone = facts();
	anyone.isNeutral = true;
	EXPECT_TRUE(WeaponNuggetRules::filterMatches(anyone));
}

TEST(WeaponNuggetRulesTest, UpgradeGates)
{
	EXPECT_TRUE(WeaponNuggetRules::upgradeGateOpen(false, false, false));
	EXPECT_FALSE(WeaponNuggetRules::upgradeGateOpen(true, false, false));
	EXPECT_TRUE(WeaponNuggetRules::upgradeGateOpen(true, true, false));
	EXPECT_FALSE(WeaponNuggetRules::upgradeGateOpen(false, false, true));
	EXPECT_FALSE(WeaponNuggetRules::upgradeGateOpen(true, true, true));
}

TEST(WeaponNuggetRulesTest, ArcIsTheTotalWidthAroundTheFacing)
{
	const float cos45 = std::cos(45.0f * 3.14159265f / 180.0f);
	EXPECT_TRUE(WeaponNuggetRules::withinArc(1.0f, 0.0f, 10.0f, 9.0f, cos45, false, false));
	EXPECT_FALSE(WeaponNuggetRules::withinArc(1.0f, 0.0f, 10.0f, 11.0f, cos45, false, false));
	EXPECT_FALSE(WeaponNuggetRules::withinArc(1.0f, 0.0f, -10.0f, 0.0f, cos45, false, false));
	EXPECT_TRUE(WeaponNuggetRules::withinArc(1.0f, 0.0f, -10.0f, 0.0f, cos45, false, true));
	EXPECT_TRUE(WeaponNuggetRules::withinArc(1.0f, 0.0f, -10.0f, 0.0f, cos45, true, false));
	EXPECT_TRUE(WeaponNuggetRules::withinArc(1.0f, 0.0f, 0.0f, 0.0f, cos45, false, false));
	EXPECT_TRUE(WeaponNuggetRules::isFullArc(0.0f));
	EXPECT_TRUE(WeaponNuggetRules::isFullArc(360.0f));
	EXPECT_FALSE(WeaponNuggetRules::isFullArc(180.0f));
}

TEST(WeaponNuggetRulesTest, ScalarNamesUseOnlyTheTargetsOwnLink)
{
	const auto matches = [](int target, std::vector<int> links, int token) {
		return WeaponNuggetRules::includesName(target, links, token,
			[](int a, int b) { return a == b; });
	};
	EXPECT_TRUE(matches(2, {1}, 2));
	EXPECT_TRUE(matches(2, {1}, 1));
	EXPECT_FALSE(matches(1, {}, 2));
	EXPECT_FALSE(matches(3, {1}, 2));
	EXPECT_FALSE(matches(4, {2}, 1));
	EXPECT_FALSE(matches(5, {}, 1));
}

TEST(WeaponNuggetRulesTest, OnlyDamageLinesExcludeALinkedUnit)
{
	const auto excludes = [](bool damageScalar, int target, std::vector<int> links, int token) {
		return WeaponNuggetRules::excludesName(damageScalar, target, links, token,
			[](int a, int b) { return a == b; });
	};
	EXPECT_TRUE(excludes(true, 2, {1}, 1));
	EXPECT_FALSE(excludes(false, 2, {1}, 1));
	EXPECT_TRUE(excludes(false, 1, {}, 1));
	EXPECT_FALSE(excludes(true, 1, {}, 2));
}

TEST(WeaponNuggetRulesTest, ABuildVariationIsIncludedByTheUnitThatListsIt)
{
	const auto includes = [](bool damageScalar, int target, std::vector<int> links, std::vector<int> listedBy, int token) {
		return WeaponNuggetRules::includesTarget(damageScalar, target, links, listedBy, token,
			[](int a, int b) { return a == b; });
	};
	EXPECT_TRUE(includes(false, 2, {}, {1}, 1));
	EXPECT_FALSE(includes(false, 1, {}, {}, 2));
	EXPECT_FALSE(includes(true, 2, {}, {1}, 1));
	EXPECT_TRUE(includes(false, 2, {1}, {}, 1));
	EXPECT_TRUE(includes(true, 2, {1}, {}, 1));
	EXPECT_FALSE(includes(false, 2, {}, {1}, 3));
}

TEST(WeaponNuggetRulesTest, ALinkToAnIncludedNameWinsOverAnExcludedName)
{
	const auto matches = [](bool damageScalar, int target, std::vector<int> links, std::vector<int> listedBy,
		std::vector<int> included, std::vector<int> excluded) {
		const auto equal = [](int a, int b) { return a == b; };
		return WeaponNuggetRules::filterMatchesLazily({false, false, true, false, true},
			[] { return true; },
			[&] { return std::any_of(included.begin(), included.end(), [&](int token) {
				return WeaponNuggetRules::includesTarget(damageScalar, target, links, listedBy, token, equal); }); },
			[] { return false; },
			[&] { return std::find(excluded.begin(), excluded.end(), target) != excluded.end(); });
	};
	constexpr int archer = 1, archerPatrol = 2, rohirrim = 3, summonedRohirrim = 4, bystander = 5;
	EXPECT_TRUE(matches(false, archerPatrol, {archer}, {}, {archer}, {archerPatrol}));
	EXPECT_TRUE(matches(false, summonedRohirrim, {rohirrim}, {}, {rohirrim}, {summonedRohirrim}));
	EXPECT_TRUE(matches(false, archerPatrol, {}, {archer}, {archer}, {archerPatrol}));
	EXPECT_FALSE(matches(false, archerPatrol, {archer}, {}, {rohirrim}, {archerPatrol}));
	EXPECT_TRUE(matches(false, archerPatrol, {archer}, {}, {archer}, {summonedRohirrim}));
	EXPECT_TRUE(matches(false, archerPatrol, {}, {archer}, {archer}, {}));
	EXPECT_TRUE(matches(false, archer, {}, {}, {archer}, {archer}));
	EXPECT_TRUE(matches(false, archerPatrol, {archer}, {}, {archer, archerPatrol}, {archerPatrol}));
	EXPECT_TRUE(matches(true, archerPatrol, {archer}, {}, {archer}, {archerPatrol}));
	EXPECT_FALSE(matches(false, bystander, {}, {}, {archer}, {}));
}

TEST(WeaponNuggetRulesTest, ALinkToAnIncludedNameWinsOverAnExcludedKind)
{
	const auto matches = [](bool damageScalar, bool excludedKind, bool includedKind, int target, std::vector<int> links,
		std::vector<int> listedBy, std::vector<int> included) {
		const auto equal = [](int a, int b) { return a == b; };
		return WeaponNuggetRules::filterMatchesLazily({false, false, true, includedKind, true},
			[] { return true; },
			[&] { return std::any_of(included.begin(), included.end(), [&](int token) {
				return WeaponNuggetRules::includesTarget(damageScalar, target, links, listedBy, token, equal); }); },
			[&] { return includedKind; },
			[&] { return excludedKind; });
	};
	constexpr int parent = 1, child = 2;
	EXPECT_TRUE(matches(false, true, false, child, {parent}, {}, {parent}));
	EXPECT_TRUE(matches(false, true, false, child, {}, {parent}, {parent}));
	EXPECT_TRUE(matches(false, true, true, child, {parent}, {}, {parent}));
	EXPECT_TRUE(matches(false, false, false, child, {parent}, {}, {parent}));
	EXPECT_TRUE(matches(false, false, false, child, {}, {parent}, {parent}));
	EXPECT_TRUE(matches(false, true, false, parent, {}, {}, {parent}));
	EXPECT_TRUE(matches(false, true, false, child, {parent}, {}, {parent, child}));
	EXPECT_FALSE(matches(false, true, true, child, {}, {}, {parent}));
	EXPECT_FALSE(matches(false, true, false, child, {}, {}, {parent}));
	EXPECT_TRUE(matches(true, true, false, child, {parent}, {}, {parent}));
}

namespace
{
struct TestScalar
{
	float m_scalar;
	bool matches;
};

float firstMatch(std::initializer_list<TestScalar> scalars)
{
	return WeaponNuggetRules::firstScalar(scalars, [](const TestScalar& scalar) { return scalar.matches; });
}
}

TEST(WeaponNuggetRulesTest, EnemyOnlyNameLeavesAnAlliedKindScalarAvailable)
{
	bool named = false;
	const bool matches = WeaponNuggetRules::filterMatchesLazily({true, false, true, false, true},
		[] { return false; }, [&] { return named = true; }, [] { return false; }, [] { return false; });
	EXPECT_FALSE(matches);
	EXPECT_FALSE(named);
	EXPECT_FLOAT_EQ(firstMatch({{3.25f, matches}, {0.5f, true}}), 0.5f);
}

TEST(WeaponNuggetRulesTest, FirstMatchingDamageLineWinsInFileOrder)
{
	EXPECT_FLOAT_EQ(300 * firstMatch({{1.2f, true}, {0.5f, true}}), 360);
	EXPECT_FLOAT_EQ(3000 * firstMatch({{1.15f, true}, {0.75f, true}}), 3450);
	EXPECT_FLOAT_EQ(110 * firstMatch({{1.2f, true}, {0.5f, true}}), 132);
	const auto excluded = [](int target, std::vector<int> links) {
		return WeaponNuggetRules::includesName(target, links, 1,
			[](int a, int b) { return a == b; });
	};
	EXPECT_FLOAT_EQ(400 * firstMatch({{0.05f, !excluded(2, {1})}, {0.7f, true}}), 280);
	EXPECT_FLOAT_EQ(500 * firstMatch({{10, !excluded(1, {})}, {2.25f, true}}), 1125);
	EXPECT_FLOAT_EQ(300 * firstMatch({{1.5f, true}, {0, true}}), 450);
	EXPECT_FLOAT_EQ(300 * firstMatch({{1.5f, false}, {0, true}}), 0);
}

TEST(WeaponNuggetRulesTest, FirstNameWinsAgainstLaterMatches)
{
	EXPECT_FLOAT_EQ(65 * firstMatch({{3.25f, true}, {3.25f, true}}), 211.25f);
	EXPECT_FLOAT_EQ(500 * firstMatch({{2.25f, true}, {0.45f, true}, {1000, true}}), 1125);
	EXPECT_FLOAT_EQ(20 * firstMatch({{6, true}, {4.5f, true}}), 120);
	EXPECT_FLOAT_EQ(firstMatch({{3.25f, false}, {0.5f, true}}), 0.5f);
}

TEST(WeaponNuggetRulesTest, UnmatchedLinesLeaveDamageUnchanged)
{
	EXPECT_FLOAT_EQ(firstMatch({}), 1.0f);
	EXPECT_FLOAT_EQ(firstMatch({{500.0f, true}, {0.5f, false}}), 500.0f);
	EXPECT_FLOAT_EQ(firstMatch({{2.0f, true}, {0.5f, true}}), 2.0f);
	EXPECT_FLOAT_EQ(firstMatch({{0.0f, true}, {2.0f, true}}), 0.0f);
}

TEST(WeaponNuggetRulesTest, DotTicksCoverTheDuration)
{
	const auto poison = WeaponNuggetRules::dotTickOffsets(0, 30, 450);
	ASSERT_EQ(poison.size(), 16u);
	EXPECT_EQ(poison.front(), 0u);
	EXPECT_EQ(poison.back(), 450u);

	const auto chill = WeaponNuggetRules::dotTickOffsets(0, 150, 450);
	EXPECT_EQ(chill, (std::vector<unsigned int>{0u, 150u, 300u, 450u}));

	const auto delayed = WeaponNuggetRules::dotTickOffsets(6, 15, 31);
	ASSERT_EQ(delayed.size(), 3u);
	EXPECT_EQ(delayed[2], 36u);

	EXPECT_EQ(WeaponNuggetRules::dotTickOffsets(4, 0, 0), std::vector<unsigned int>{4u});
	EXPECT_EQ(WeaponNuggetRules::dotTickOffsets(0, 30, 0), std::vector<unsigned int>{0u});
}

TEST(WeaponNuggetRulesTest, DamageTapersLinearlyToTheAuthoredEdgeDamage)
{
	EXPECT_FLOAT_EQ(WeaponNuggetRules::taperedDamage(7250.0f, -1.0f, 0.0f, 175.0f, 100.0f), 7250.0f);
	EXPECT_FLOAT_EQ(WeaponNuggetRules::taperedDamage(7250.0f, 175.0f, 0.0f, 175.0f, 0.0f), 7250.0f);
	EXPECT_FLOAT_EQ(WeaponNuggetRules::taperedDamage(7250.0f, 175.0f, 0.0f, 175.0f, 175.0f), 175.0f);
	EXPECT_FLOAT_EQ(WeaponNuggetRules::taperedDamage(7250.0f, 175.0f, 0.0f, 175.0f, 100.0f), 7250.0f - 7075.0f * (100.0f / 175.0f));
	EXPECT_FLOAT_EQ(WeaponNuggetRules::taperedDamage(7250.0f, 175.0f, 0.0f, 175.0f, 300.0f), 175.0f);
	EXPECT_FLOAT_EQ(WeaponNuggetRules::taperedDamage(100.0f, 0.0f, 20.0f, 120.0f, 10.0f), 100.0f);
	EXPECT_FLOAT_EQ(WeaponNuggetRules::taperedDamage(100.0f, 0.0f, 20.0f, 120.0f, 70.0f), 50.0f);
	EXPECT_FLOAT_EQ(WeaponNuggetRules::taperedDamage(100.0f, 0.0f, 50.0f, 50.0f, 40.0f), 100.0f);
}

TEST(WeaponNuggetRulesTest, ANewDotReplacesTheRecordOnlyWithMoreDamageLeft)
{
	EXPECT_TRUE(WeaponNuggetRules::dotReplaces(450.0f, 9.0f, 300.0f, 9.0f));
	EXPECT_FALSE(WeaponNuggetRules::dotReplaces(300.0f, 9.0f, 300.0f, 9.0f));
	EXPECT_FALSE(WeaponNuggetRules::dotReplaces(450.0f, 5.0f, 300.0f, 9.0f));
	EXPECT_TRUE(WeaponNuggetRules::dotReplaces(450.0f, 7.0f, 300.0f, 9.0f));
}

TEST(WeaponNuggetRulesTest, HeightAndMinimumRadiusLimitsOnlyApplyWhenAuthored)
{
	EXPECT_FALSE(WeaponNuggetRules::aboveDamageHeightLimit(-1.0f, 500.0f));
	EXPECT_FALSE(WeaponNuggetRules::aboveDamageHeightLimit(1.0f, 1.0f));
	EXPECT_TRUE(WeaponNuggetRules::aboveDamageHeightLimit(1.0f, 1.5f));
	EXPECT_TRUE(WeaponNuggetRules::aboveDamageHeightLimit(0.0f, 0.1f));
	EXPECT_FALSE(WeaponNuggetRules::insideMinimumRadius(0.0f, 0.0f));
	EXPECT_TRUE(WeaponNuggetRules::insideMinimumRadius(30.0f, 29.0f * 29.0f));
	EXPECT_FALSE(WeaponNuggetRules::insideMinimumRadius(30.0f, 30.0f * 30.0f));
}

TEST(WeaponNuggetRulesTest, ProjectileSpeedClampsOnlyWithAMaximum)
{
	EXPECT_FLOAT_EQ(WeaponNuggetRules::clampProjectileSpeed(16.0f, 0.0f), 16.0f);
	EXPECT_FLOAT_EQ(WeaponNuggetRules::clampProjectileSpeed(18.0f, 16.03f), 16.03f);
	EXPECT_FLOAT_EQ(WeaponNuggetRules::clampProjectileSpeed(9.0f, 16.03f), 9.0f);
}

TEST(WeaponNuggetRulesTest, HitPercentageRolls)
{
	EXPECT_FALSE(WeaponNuggetRules::needsHitRoll(100.0f));
	EXPECT_TRUE(WeaponNuggetRules::needsHitRoll(70.0f));
	EXPECT_TRUE(WeaponNuggetRules::rollHits(69, 70.0f));
	EXPECT_FALSE(WeaponNuggetRules::rollHits(70, 70.0f));
	EXPECT_FALSE(WeaponNuggetRules::rollHits(0, 0.0f));
	int hits = 0;
	for (int roll = 0; roll < 100; ++roll)
		hits += WeaponNuggetRules::rollHits(roll, 77.0f) ? 1 : 0;
	EXPECT_EQ(hits, 77);
}

TEST(WeaponNuggetRulesTest, NoneWithMarketplaceNameMatchesOnlyTheMarketplace)
{
	auto marketplace = facts();
	marketplace.ruleNone = true;
	marketplace.hasIncludedNames = true;
	marketplace.includedByName = true;
	EXPECT_TRUE(WeaponNuggetRules::filterMatches(marketplace));

	auto otherStructure = marketplace;
	otherStructure.includedByName = false;
	EXPECT_FALSE(WeaponNuggetRules::filterMatches(otherStructure));
}

TEST(WeaponNuggetRulesTest, ModifierNuggetScansAPositionalImpactAtLeastOneUnitWide)
{
	EXPECT_EQ(WeaponNuggetRules::modifierNuggetScanRadius(0.0f, false), 1.0f);
	EXPECT_EQ(WeaponNuggetRules::modifierNuggetScanRadius(0.5f, false), 1.0f);
	EXPECT_EQ(WeaponNuggetRules::modifierNuggetScanRadius(80.0f, false), 80.0f);
	EXPECT_EQ(WeaponNuggetRules::modifierNuggetScanRadius(0.0f, true), 0.0f);
	EXPECT_EQ(WeaponNuggetRules::modifierNuggetScanRadius(0.5f, true), 0.5f);
	EXPECT_EQ(WeaponNuggetRules::modifierNuggetScanRadius(80.0f, true), 80.0f);
}

TEST(WeaponNuggetRulesTest, LazyEvaluationAgreesWithTheDecisionTable)
{
	constexpr unsigned factCount = 18;
	for (unsigned bits = 0; bits < (1u << factCount); ++bits)
	{
		const auto bit = [bits](unsigned index) { return ((bits >> index) & 1u) != 0; };
		WeaponNuggetRules::FilterFacts f{};
		f.ruleAll = bit(0);
		f.ruleNone = bit(1);
		f.wantsSelf = bit(2);
		f.wantsAllies = bit(3);
		f.wantsEnemies = bit(4);
		f.wantsNeutrals = bit(5);
		f.wantsSamePlayer = bit(6);
		f.isSelf = bit(7);
		f.isAlly = bit(8);
		f.isEnemy = bit(9);
		f.isNeutral = bit(10);
		f.isSamePlayer = bit(11);
		f.includedByName = bit(12);
		f.excludedByName = bit(13);
		f.hasIncludedKinds = bit(14);
		f.includedByKind = bit(15);
		f.excludedByKind = bit(16);
		f.hasIncludedNames = bit(17);
		if (f.includedByName && !f.hasIncludedNames)
			continue;
		const WeaponNuggetRules::FilterRules rules{
			f.wantsSelf || f.wantsAllies || f.wantsEnemies || f.wantsNeutrals || f.wantsSamePlayer,
			f.ruleAll, f.ruleNone, f.hasIncludedKinds, f.hasIncludedNames };
		const bool lazy = WeaponNuggetRules::filterMatchesLazily(rules,
			[&f] { return WeaponNuggetRules::relationshipMatches(f); },
			[&f] { return f.includedByName; },
			[&f] { return f.includedByKind; },
			[&f] { return f.excludedByKind || f.excludedByName; });
		ASSERT_EQ(lazy, WeaponNuggetRules::filterMatches(f)) << bits;
	}
}

TEST(WeaponNuggetRulesTest, FacesWithinAllArcsRejectsVictimOutsideNarrowArc)
{
	const float cosHalf = std::cos(22.5f * 3.14159265f / 180.0f);
	const std::vector<WeaponNuggetRules::ArcSpec> arcs{ { cosHalf, false, false } };
	const float heading = 0.969f;
	const float bearing = 2.906f;
	EXPECT_FALSE(WeaponNuggetRules::facesWithinAllArcs(std::cos(heading), std::sin(heading),
		std::cos(bearing), std::sin(bearing), arcs));
	EXPECT_TRUE(WeaponNuggetRules::facesWithinAllArcs(std::cos(bearing), std::sin(bearing),
		std::cos(bearing), std::sin(bearing), arcs));
}

TEST(WeaponNuggetRulesTest, FacesWithinAllArcsIgnoresFullArcAndEmptyList)
{
	EXPECT_TRUE(WeaponNuggetRules::facesWithinAllArcs(1.0f, 0.0f, -1.0f, 0.0f, {}));
	EXPECT_TRUE(WeaponNuggetRules::facesWithinAllArcs(1.0f, 0.0f, -1.0f, 0.0f, { { -1.0f, true, false } }));
}

TEST(WeaponNuggetRulesTest, ContactTurnRequiresEveryDamageArcToMiss)
{
	struct Nugget
	{
		float m_damageArc;
		float m_cosHalfDamageArc;
		float m_radius;
		bool m_damageArcInverted = false;
		bool damage = true;
		bool dealsDamage() const { return damage; }
	};
	std::vector<Nugget> arcs;
	const auto misses = [&](float x, float y) {
		return WeaponNuggetRules::missesEveryForwardArc(1.0f, 0.0f, x, y, arcs);
	};
	EXPECT_FALSE(misses(-1, 0));
	arcs.push_back({360, -1, 0, false, false});
	EXPECT_FALSE(misses(-1, 0));
	arcs.push_back({30, 0.9659258f, 5});
	arcs.push_back({60, 0.8660254f, 50});
	EXPECT_TRUE(misses(0.809f, 0.588f));
	EXPECT_FALSE(misses(0.94f, 0.342f));
	EXPECT_FALSE(misses(1, 0));
	EXPECT_FALSE(misses(0, 0));
	arcs.back() = {180, 0, 50};
	EXPECT_FALSE(misses(0, 1));
	arcs.back().m_damageArcInverted = true;
	EXPECT_FALSE(misses(-1, 0));
	arcs.back() = {360, -1, 50};
	EXPECT_FALSE(misses(-1, 0));
	arcs.back() = {60, 0.8660254f, 0};
	EXPECT_FALSE(misses(-1, 0));
}

TEST(WeaponNuggetRulesTest, RotatesWithoutMovingNeedsNoPivotAndZeroMinTurnSpeed)
{
	const float unset = 99999999.0f;
	EXPECT_TRUE(WeaponNuggetRules::rotatesWithoutMoving(0.0f, 0.0f));
	EXPECT_FALSE(WeaponNuggetRules::rotatesWithoutMoving(0.0f, unset));
	EXPECT_FALSE(WeaponNuggetRules::rotatesWithoutMoving(1.0f, 0.0f));
	EXPECT_FALSE(WeaponNuggetRules::rotatesWithoutMoving(1.0f, 100.0f));
	EXPECT_FALSE(WeaponNuggetRules::rotatesWithoutMoving(0.0f, 100.0f));
}

TEST(WeaponNuggetRulesTest, TargetlessSelfPositionPulseDoesNotOrderSlavesToAttack)
{
	EXPECT_FALSE(WeaponNuggetRules::shouldOrderNuggetSlaves(false, true, true));
	EXPECT_FALSE(WeaponNuggetRules::shouldOrderNuggetSlaves(false, false, false));
	EXPECT_TRUE(WeaponNuggetRules::shouldOrderNuggetSlaves(true, true, true));
	EXPECT_TRUE(WeaponNuggetRules::shouldOrderNuggetSlaves(true, false, false));
	EXPECT_TRUE(WeaponNuggetRules::shouldOrderNuggetSlaves(false, true, false));
}

TEST(WeaponNuggetRulesTest, FlyingObjectsCreditTheirLauncherWithoutTheProjectileKind)
{
	EXPECT_TRUE(WeaponNuggetRules::creditsLauncher(false, true));
	EXPECT_TRUE(WeaponNuggetRules::creditsLauncher(true, false));
	EXPECT_TRUE(WeaponNuggetRules::creditsLauncher(true, true));
	EXPECT_FALSE(WeaponNuggetRules::creditsLauncher(false, false));
}

TEST(WeaponNuggetRulesTest, ObjectOfAProjectileBelongsToItsLauncher)
{
	const int source = 1;
	const int launcher = 2;
	EXPECT_EQ(WeaponNuggetRules::creationProducer(true, &source, &launcher), &launcher);
	EXPECT_EQ(WeaponNuggetRules::creationProducer(false, &source, &launcher), &source);
}

TEST(WeaponNuggetRulesTest, ObjectOfAProjectileWithoutALivingLauncherBelongsToTheProjectile)
{
	const int source = 1;
	EXPECT_EQ(WeaponNuggetRules::creationProducer<int>(true, &source, nullptr), &source);
	EXPECT_EQ(WeaponNuggetRules::creationProducer<int>(false, nullptr, nullptr), nullptr);
}

TEST(WeaponNuggetRulesTest, DamageScalarNoneRequiresAllIncludedKinds)
{
	const auto matches = [](bool ruleNone, bool ruleAny, unsigned targetKinds, unsigned includeKinds, bool hasIncludeNames,
		bool includedByName) {
		const bool hasIncludeKinds = includeKinds != 0;
		const WeaponNuggetRules::FilterRules rules{ false, false, ruleNone, hasIncludeKinds, hasIncludeNames };
		const auto byKind = [&]() {
			return WeaponNuggetRules::damageScalarMatchesIncludedKinds(ruleNone, ruleAny, hasIncludeKinds,
				(targetKinds & includeKinds) == includeKinds, (targetKinds & includeKinds) != 0);
		};
		return WeaponNuggetRules::filterMatchesLazily(rules, [] { return true; },
			[includedByName] { return includedByName; }, byKind, [] { return false; });
	};

	constexpr unsigned infantry = 1u << 0;
	constexpr unsigned hero = 1u << 1;
	constexpr unsigned monster = 1u << 2;
	constexpr unsigned structure = 1u << 3;
	constexpr unsigned cavalry = 1u << 4;

	EXPECT_FALSE(matches(true, false, infantry, infantry | hero, false, false));
	EXPECT_TRUE(matches(true, false, infantry | hero, infantry | hero, false, false));
	EXPECT_FALSE(matches(true, false, hero, infantry | hero, false, false));

	EXPECT_FALSE(matches(true, false, infantry | hero, hero | monster, false, false));
	EXPECT_TRUE(matches(true, false, hero | monster, hero | monster, false, false));

	EXPECT_TRUE(matches(false, true, infantry | hero, hero | structure, false, false));
	EXPECT_TRUE(matches(false, true, structure, hero | structure, false, false));
	EXPECT_FALSE(matches(false, true, infantry, hero | structure, false, false));

	EXPECT_TRUE(matches(true, false, cavalry, cavalry, false, false));
	EXPECT_TRUE(matches(true, false, infantry, 0, true, true));
	EXPECT_FALSE(matches(true, false, infantry, 0, true, false));
}

TEST(WeaponNuggetRulesTest, SiegePreFireAimPositionSnapshotsMobileTargetsOnly)
{
	EXPECT_TRUE(WeaponNuggetRules::usesPreFireAimPosition(true, true, false, 0.0f, 4u, true, false));
	EXPECT_FALSE(WeaponNuggetRules::usesPreFireAimPosition(true, true, false, 0.0f, 4u, true, true));
	EXPECT_FALSE(WeaponNuggetRules::usesPreFireAimPosition(true, false, false, 0.0f, 4u, true, false));
	EXPECT_FALSE(WeaponNuggetRules::usesPreFireAimPosition(true, true, true, 0.0f, 4u, true, false));
	EXPECT_FALSE(WeaponNuggetRules::usesPreFireAimPosition(true, true, false, 0.25f, 4u, true, false));
	EXPECT_FALSE(WeaponNuggetRules::usesPreFireAimPosition(true, true, false, 0.0f, 0u, true, false));
	EXPECT_FALSE(WeaponNuggetRules::usesPreFireAimPosition(false, true, false, 0.0f, 4u, true, false));
	EXPECT_FALSE(WeaponNuggetRules::usesPreFireAimPosition(true, true, false, 0.0f, 4u, false, false));

	EXPECT_TRUE(WeaponNuggetRules::matchesPreFireAimTarget(true, 42u, 42u));
	EXPECT_FALSE(WeaponNuggetRules::matchesPreFireAimTarget(true, 42u, 99u));
	EXPECT_FALSE(WeaponNuggetRules::matchesPreFireAimTarget(false, 42u, 42u));
	EXPECT_FALSE(WeaponNuggetRules::matchesPreFireAimTarget(true, 0u, 0u));

	const auto storedStanding = WeaponNuggetRules::resolvePreFireAimShot(true, 42u, true, true, 50.0f);
	EXPECT_EQ(storedStanding.observerTargetId, 42u);
	EXPECT_EQ(storedStanding.lastShotTargetId, 42u);
	EXPECT_EQ(storedStanding.projectileVictimId, 0u);
	EXPECT_FALSE(storedStanding.appliesInfantryScatter);
	EXPECT_FLOAT_EQ(storedStanding.aimZ, 50.0f);

	const auto normalObject = WeaponNuggetRules::resolvePreFireAimShot(false, 42u, true, true, 50.0f);
	EXPECT_EQ(normalObject.observerTargetId, 42u);
	EXPECT_EQ(normalObject.lastShotTargetId, 42u);
	EXPECT_EQ(normalObject.projectileVictimId, 42u);
	EXPECT_TRUE(normalObject.appliesInfantryScatter);
}

TEST(WeaponNuggetRulesTest, ScatteredBowCanHitAnOffsetBuildingPart)
{
	using namespace WeaponNuggetRules;
	const ArrowBounds part{5, 6, 0, 15, false};
	const ArrowBounds::Point start{-75, 12, 6}, aim{0, 12, 0};
	EXPECT_FALSE(part.intersects(start, aim));
	EXPECT_TRUE(part.intersectsAt(start, aim, {0, 12, 0}, 1, 0));
	EXPECT_FALSE(part.intersectsAt(start, aim, {0, 12, 8}, 1, 0));
}

TEST(WeaponNuggetRulesTest, SingleSampleArrowTravelsToTheDestination)
{
	using namespace WeaponNuggetRules;
	const ArrowBounds box{10, 5, 0, 15, false};
	const ArrowBounds::Point muzzle{-75, 0, 6};
	const ArrowBounds::Point aim{0, 0, 0};
	EXPECT_TRUE(box.intersects(muzzle, arrowTravelPoint(1, muzzle, aim)));
	EXPECT_FALSE(box.intersects(muzzle, arrowTravelPoint(2, muzzle, aim)));
}

TEST(WeaponNuggetRulesTest, ScatteredBowRequiresContactWithTheBuilding)
{
	using namespace WeaponNuggetRules;
	const ArrowBounds box{10, 5, 0, 15, false};
	EXPECT_TRUE(box.intersects({-75, 0, 6}, {0, 0, 0}));
	EXPECT_TRUE(box.intersects({-75, 0, 6}, {15, 0, 0}));
	EXPECT_FALSE(box.intersects({-75, 0, 6}, {-11, 0, 0}));
	EXPECT_FALSE(box.intersects({-75, 6, 6}, {15, 6, 0}));
	EXPECT_FALSE(box.intersects({-75, 0, 20}, {15, 0, 18}));
	const ArrowBounds tower{10, 10, 0, 20, true};
	EXPECT_FALSE(tower.intersects({9, 9, 8}, {9, 9, 0}));
	EXPECT_TRUE(tower.intersects({9, 9, 8}, {0, 0, 0}));
	const ScatteredFlight shot{false, false, false, false, false, false};
	EXPECT_EQ(1u, flightFramesToDetonation(2, scatteredArrowContact(shot, true, true, true)));
	EXPECT_FALSE(scatteredArrowContact(shot, false, true, true));
	EXPECT_FALSE(scatteredArrowContact(shot, true, false, true));
	EXPECT_FALSE(scatteredArrowContact(shot, true, true, false));
	EXPECT_FALSE(scatteredArrowContact({true, false, false, false, false, false}, true, true, true));
	EXPECT_FALSE(scatteredArrowContact({false, true, false, false, false, false}, true, true, true));
	EXPECT_FALSE(scatteredArrowContact({false, false, true, false, false, false}, true, true, true));
	EXPECT_FALSE(scatteredArrowContact({false, false, false, true, false, false}, true, true, true));
	EXPECT_FALSE(scatteredArrowContact({false, false, false, false, true, false}, true, true, true));
	EXPECT_FALSE(scatteredArrowContact({false, false, false, false, false, true}, true, true, true));
}

TEST(WeaponNuggetRulesTest, ArrowWarheadTakesDirectDamageNuggetsIncludingThrownAxes)
{
	using namespace WeaponNuggetRules;
	EXPECT_FALSE(ArrowWarhead{}.qualifies());
	ArrowWarhead took;
	took.addDamage(0, true);
	took.addDamage(0, true);
	EXPECT_TRUE(took.qualifies());
	ArrowWarhead splash = took;
	splash.addDamage(5, true);
	EXPECT_FALSE(splash.qualifies());
	ArrowWarhead siege = took;
	siege.addDamage(0, false);
	EXPECT_FALSE(siege.qualifies());
}

TEST(WeaponNuggetRulesTest, OrdinaryArrowStartsOnFirstTravelSample)
{
	using namespace WeaponNuggetRules;
	const BowFlight arrow{true, false, true, false, false, false};
	const bool skip = skipsBowLaunchPoint(arrow);
	for (unsigned int count = 1; count <= 4; ++count)
	{
		EXPECT_EQ(count == 1 ? 0u : 1u, initialFlightPathStep(skip, count));
		EXPECT_EQ(count <= 2 ? 1u : count - 1, flightFramesToDetonation(count, skip));
	}
	EXPECT_EQ(0u, initialFlightPathStep(skip, 0));
}

TEST(WeaponNuggetRulesTest, GroundSiegeAndSpecialFlightsKeepTheirLaunchSample)
{
	using namespace WeaponNuggetRules;
	EXPECT_FALSE(skipsBowLaunchPoint({false, false, true, false, false, false}));
	EXPECT_FALSE(skipsBowLaunchPoint({true, true, true, false, false, false}));
	EXPECT_FALSE(skipsBowLaunchPoint({true, false, false, false, false, false}));
	EXPECT_FALSE(skipsBowLaunchPoint({true, false, true, true, false, false}));
	EXPECT_FALSE(skipsBowLaunchPoint({true, false, true, false, true, false}));
	EXPECT_FALSE(skipsBowLaunchPoint({true, false, true, false, false, true}));
}

TEST(WeaponNuggetRulesTest, StoredPositionSiegeFlightStartsAtStepOne)
{
	EXPECT_EQ(WeaponNuggetRules::initialFlightPathStep(true, 4u), 1u);
	EXPECT_EQ(WeaponNuggetRules::initialFlightPathStep(true, 2u), 1u);
	EXPECT_EQ(WeaponNuggetRules::initialFlightPathStep(true, 1u), 0u);
	EXPECT_EQ(WeaponNuggetRules::initialFlightPathStep(false, 4u), 0u);

	EXPECT_EQ(WeaponNuggetRules::flightFramesToDetonation(4u, true), 3u);
	EXPECT_EQ(WeaponNuggetRules::flightFramesToDetonation(8u, true), 7u);
	EXPECT_EQ(WeaponNuggetRules::flightFramesToDetonation(13u, true), 12u);
	EXPECT_EQ(WeaponNuggetRules::flightFramesToDetonation(4u, false), 4u);
}

TEST(WeaponNuggetRulesTest, DelayedMeleeDamageNuggetAboveOneMsLandsOneFrameLater)
{
	EXPECT_EQ(WeaponNuggetRules::damageNuggetDelayFrames(1, true, true, true), 2u);
	EXPECT_EQ(WeaponNuggetRules::damageNuggetDelayFrames(0, true, true, false), 0u);
	EXPECT_EQ(WeaponNuggetRules::damageNuggetDelayFrames(1, true, true, false), 1u);
	EXPECT_EQ(WeaponNuggetRules::damageNuggetDelayFrames(1, false, true, true), 1u);
	EXPECT_EQ(WeaponNuggetRules::damageNuggetDelayFrames(1, true, false, true), 1u);
}

TEST(WeaponNuggetRulesTest, AVictimlessArrowStrikesTheBodyItLandsOn)
{
	EXPECT_TRUE(WeaponNuggetRules::strikesBodyAtLandingSpot({true, true, 0.0f}));
	EXPECT_FALSE(WeaponNuggetRules::strikesBodyAtLandingSpot({false, true, 0.0f}));
	EXPECT_FALSE(WeaponNuggetRules::strikesBodyAtLandingSpot({true, false, 0.0f}));
	EXPECT_FALSE(WeaponNuggetRules::strikesBodyAtLandingSpot({true, true, 5.0f}));
}

TEST(WeaponNuggetRulesTest, OnlyTheNearestBodyCoveringTheLandingSpotIsStruck)
{
	EXPECT_TRUE(WeaponNuggetRules::nearerCoveringBody(64.0f, 8.0f, 1.0e9f));
	EXPECT_FALSE(WeaponNuggetRules::nearerCoveringBody(65.0f, 8.0f, 1.0e9f));
	EXPECT_FALSE(WeaponNuggetRules::nearerCoveringBody(36.0f, 8.0f, 25.0f));
}

TEST(WeaponNuggetRulesTest, AMissedShotFallsOutsideTheTargetOnTheShootersSide)
{
	const float pi = 3.14159265f;
	const auto soldier = WeaponNuggetRules::missedShotSpread(8.0f, 16.0f, 1.0f);
	EXPECT_FLOAT_EQ(soldier.nearest, 13.0f);
	EXPECT_FLOAT_EQ(soldier.farthest, 16.0f);
	EXPECT_FLOAT_EQ(soldier.firstBearing, 1.0f - pi / 2.0f);
	EXPECT_FLOAT_EQ(soldier.lastBearing, 1.0f + pi / 2.0f);

	const auto troll = WeaponNuggetRules::missedShotSpread(17.6f, 16.0f, 0.0f);
	EXPECT_FLOAT_EQ(troll.nearest, 16.0f);
	EXPECT_FLOAT_EQ(troll.farthest, 16.0f);
}

TEST(WeaponNuggetRulesTest, AMissedShotDistanceRunsFromTheNearestToTheFarthest)
{
	const auto wide = WeaponNuggetRules::missedShotSpread(8.0f, 20.0f, 0.0f);
	EXPECT_FLOAT_EQ(WeaponNuggetRules::missedShotDistance(wide, 0.0f), 13.0f);
	EXPECT_FLOAT_EQ(WeaponNuggetRules::missedShotDistance(wide, 0.5f), 16.5f);
	EXPECT_FLOAT_EQ(WeaponNuggetRules::missedShotDistance(wide, 1.0f), 20.0f);
	const auto narrow = WeaponNuggetRules::missedShotSpread(8.0f, 10.0f, 0.0f);
	EXPECT_FLOAT_EQ(WeaponNuggetRules::missedShotDistance(narrow, 0.0f), 10.0f);
	EXPECT_FLOAT_EQ(WeaponNuggetRules::missedShotDistance(narrow, 1.0f), 10.0f);
}
