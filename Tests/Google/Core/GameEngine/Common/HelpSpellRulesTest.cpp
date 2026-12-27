#include "Common/HelpSpellRules.h"

#include <gtest/gtest.h>

using HelpSpellRules::Unit;
using HelpSpellRules::chooseTarget;
using HelpSpellRules::framesToNextLook;
using HelpSpellRules::isEnemyHit;
using HelpSpellRules::isLookFrame;

TEST(HelpSpellRules, UnhurtAttackersGetNoSpell)
{
	EXPECT_EQ(-1, chooseTarget({{70, 4, 1600.0f, 1140.0f, true, 0}, {90, 4, 1600.0f, 1260.0f, true, 0}}, 4, 134));
	EXPECT_EQ(-1, chooseTarget({}, 4, 134));
}

TEST(HelpSpellRules, LowestIdOfTheFightingUnitsWinsWhereverItStandsInTheList)
{
	EXPECT_EQ(1, chooseTarget({{115, 4, 1355.0f, 1174.0f, true, 49}, {94, 4, 1355.0f, 1121.0f, true, 0}, {73, 4, 1500.0f, 1121.0f, false, 0}}, 4, 49));
}

TEST(HelpSpellRules, StruckUnitCountsWithoutFighting)
{
	EXPECT_EQ(0, chooseTarget({{70, 4, 0.0f, 0.0f, false, 100}, {90, 4, 0.0f, 0.0f, true, 0}}, 4, 110));
	EXPECT_EQ(-1, chooseTarget({{70, 4, 0.0f, 0.0f, false, 100}, {90, 4, 0.0f, 0.0f, true, 0}}, 4, 111));
}

TEST(HelpSpellRules, UnhurtFirstUnitBlocksTheOthers)
{
	EXPECT_EQ(-1, chooseTarget({{70, 4, 0.0f, 0.0f, true, 0}, {90, 4, 570.0f, 0.0f, true, 100}}, 4, 100));
	EXPECT_EQ(1, chooseTarget({{70, 4, 0.0f, 0.0f, false, 0}, {90, 4, 570.0f, 0.0f, true, 100}}, 4, 100));
}

TEST(HelpSpellRules, HitOnANeighbourOpensTheGate)
{
	EXPECT_EQ(0, chooseTarget({{73, 4, 0.0f, 0.0f, true, 0}, {136, 4, 0.0f, 316.0f, true, 63}}, 4, 63));
	EXPECT_EQ(0, chooseTarget({{73, 4, 0.0f, 0.0f, true, 0}, {136, 4, 0.0f, 338.0f, true, 161}}, 4, 161));
	EXPECT_EQ(0, chooseTarget({{73, 4, 0.0f, 0.0f, true, 0}, {136, 4, 0.0f, 400.0f, true, 63}}, 4, 63));
	EXPECT_EQ(-1, chooseTarget({{73, 4, 0.0f, 0.0f, true, 0}, {136, 4, 0.0f, 401.0f, true, 63}}, 4, 63));
}

TEST(HelpSpellRules, OnlyTheCastersOwnUnitsCount)
{
	EXPECT_EQ(1, chooseTarget({{70, 3, 500.0f, 0.0f, true, 0}, {90, 4, 0.0f, 0.0f, true, 100}}, 4, 100));
	EXPECT_EQ(-1, chooseTarget({{70, 3, 0.0f, 0.0f, true, 100}, {90, 4, 0.0f, 0.0f, true, 0}}, 4, 100));
	EXPECT_EQ(-1, chooseTarget({{70, 3, 0.0f, 0.0f, true, 100}}, 4, 100));
}

TEST(HelpSpellRules, HitOfAnAttackerThatIsGoneCountsThroughItsPlayer)
{
	EXPECT_TRUE(isEnemyHit(true, true, false));
	EXPECT_FALSE(isEnemyHit(true, false, true));
	EXPECT_TRUE(isEnemyHit(false, false, true));
	EXPECT_FALSE(isEnemyHit(false, false, false));
}

TEST(HelpSpellRules, LooksKeepTheirBeatWheneverTheBookBecomesReady)
{
	EXPECT_FALSE(isLookFrame(21));
	EXPECT_TRUE(isLookFrame(26));
	EXPECT_FALSE(isLookFrame(27));
	EXPECT_TRUE(isLookFrame(31));
	EXPECT_EQ(25u, framesToNextLook(1));
	EXPECT_EQ(5u, framesToNextLook(21));
	EXPECT_EQ(5u, framesToNextLook(26));
	EXPECT_EQ(4u, framesToNextLook(27));
	EXPECT_EQ(1u, framesToNextLook(30));
	EXPECT_EQ(5u, framesToNextLook(31));
}
