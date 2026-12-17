#include "Common/UpgradeSoundRules.h"

#include <gtest/gtest.h>

TEST(UpgradeSoundRules, ResearchSoundSuppressesTheFallbackEvent)
{
	const auto both = UpgradeSoundRules::forCompletion(true, true);
	EXPECT_TRUE(both.playResearchSound);
	EXPECT_FALSE(both.queueFallbackEva);

	const auto soundOnly = UpgradeSoundRules::forCompletion(true, false);
	EXPECT_TRUE(soundOnly.playResearchSound);
	EXPECT_FALSE(soundOnly.queueFallbackEva);
}

TEST(UpgradeSoundRules, FallbackEventOnlyWhenNothingElseAnnouncesTheUpgrade)
{
	const auto evaOnly = UpgradeSoundRules::forCompletion(false, true);
	EXPECT_FALSE(evaOnly.playResearchSound);
	EXPECT_FALSE(evaOnly.queueFallbackEva);

	const auto neither = UpgradeSoundRules::forCompletion(false, false);
	EXPECT_FALSE(neither.playResearchSound);
	EXPECT_TRUE(neither.queueFallbackEva);
}
