#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "Common/PlayerTemplateRules.h"

TEST(PlayerTemplateRulesTest, SelectsMpVariantWithSpFallback)
{
	const std::string sp = "GoodSpellBook";
	const std::string mp = "MenSpellBook";
	const std::string empty;

	EXPECT_EQ(PlayerTemplateRules::selectVariant(false, mp, sp), "GoodSpellBook");
	EXPECT_EQ(PlayerTemplateRules::selectVariant(true, mp, sp), "MenSpellBook");
	EXPECT_EQ(PlayerTemplateRules::selectVariant(true, empty, sp), "GoodSpellBook");
}

TEST(PlayerTemplateRulesTest, SelectsLevelVariantWithSpFallback)
{
	EXPECT_EQ(PlayerTemplateRules::selectLevelVariant(false, 25, 10), 10);
	EXPECT_EQ(PlayerTemplateRules::selectLevelVariant(true, 25, 10), 25);
	EXPECT_EQ(PlayerTemplateRules::selectLevelVariant(true, 0, 10), 10);
}
