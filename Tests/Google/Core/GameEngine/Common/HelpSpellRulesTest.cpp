#include "Common/HelpSpellRules.h"

#include <gtest/gtest.h>

using HelpSpellRules::Unit;
using HelpSpellRules::chooseTarget;

TEST(HelpSpellRules, UnhurtAttackersGetNoSpell)
{
	EXPECT_EQ(-1, chooseTarget({{70, 1600.0f, 1140.0f, true, 0}, {90, 1600.0f, 1260.0f, true, 0}}, 134));
	EXPECT_EQ(-1, chooseTarget({}, 134));
}

TEST(HelpSpellRules, LowestIdOfTheFightingUnitsWinsWhereverItStandsInTheList)
{
	EXPECT_EQ(1, chooseTarget({{115, 1355.0f, 1174.0f, true, 49}, {94, 1355.0f, 1121.0f, true, 0}, {73, 1500.0f, 1121.0f, false, 0}}, 49));
}

TEST(HelpSpellRules, StruckUnitCountsWithoutFighting)
{
	EXPECT_EQ(0, chooseTarget({{70, 0.0f, 0.0f, false, 100}, {90, 0.0f, 0.0f, true, 0}}, 110));
	EXPECT_EQ(-1, chooseTarget({{70, 0.0f, 0.0f, false, 100}, {90, 0.0f, 0.0f, true, 0}}, 111));
}

TEST(HelpSpellRules, UnhurtFirstUnitBlocksTheOthers)
{
	EXPECT_EQ(-1, chooseTarget({{70, 0.0f, 0.0f, true, 0}, {90, 570.0f, 0.0f, true, 100}}, 100));
	EXPECT_EQ(1, chooseTarget({{70, 0.0f, 0.0f, false, 0}, {90, 570.0f, 0.0f, true, 100}}, 100));
}

TEST(HelpSpellRules, HitOnANeighbourOpensTheGate)
{
	EXPECT_EQ(0, chooseTarget({{73, 0.0f, 0.0f, true, 0}, {136, 0.0f, 316.0f, true, 63}}, 63));
	EXPECT_EQ(0, chooseTarget({{73, 0.0f, 0.0f, true, 0}, {136, 0.0f, 338.0f, true, 161}}, 161));
	EXPECT_EQ(0, chooseTarget({{73, 0.0f, 0.0f, true, 0}, {136, 0.0f, 400.0f, true, 63}}, 63));
	EXPECT_EQ(-1, chooseTarget({{73, 0.0f, 0.0f, true, 0}, {136, 0.0f, 401.0f, true, 63}}, 63));
}
