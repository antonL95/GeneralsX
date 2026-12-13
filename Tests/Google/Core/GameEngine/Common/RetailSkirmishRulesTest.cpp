#include "Common/RetailSkirmishRules.h"

#include <gtest/gtest.h>

TEST(RetailSkirmishRules, RingHeroesDefaultsOnAndActivatesMode)
{
	const RetailSkirmishRules rules;
	EXPECT_EQ(rules.commandPointFactor, 0);
	EXPECT_TRUE(rules.ringHeroes);
	EXPECT_FALSE(rules.customHeroes);
	EXPECT_TRUE(isRetailGameModeActive(rules, "ringheroes"));
	EXPECT_TRUE(isRetailGameModeActive(rules, "RingHeroes"));
	EXPECT_FALSE(isRetailGameModeActive(rules, "other"));
}

TEST(RetailSkirmishRules, ExplicitOffDisablesRingHeroes)
{
	RetailSkirmishRules rules;
	rules.ringHeroes = false;
	EXPECT_FALSE(rules.ringHeroes);
	EXPECT_FALSE(isRetailGameModeActive(rules, "ringheroes"));
}

TEST(RetailSkirmishRules, SerializesAndParsesDefaultOnAndExplicitOff)
{
	const RetailSkirmishRules defaultMatch;
	EXPECT_EQ(serializeRetailSkirmishRuleOptions(defaultMatch), "");

	RetailSkirmishRules parsedDefault;
	EXPECT_FALSE(applyRetailSkirmishRuleOption(parsedDefault, "US", "1"));
	EXPECT_TRUE(parsedDefault.ringHeroes);
	EXPECT_TRUE(isRetailGameModeActive(parsedDefault, "ringheroes"));

	RetailSkirmishRules offWithoutFactor;
	offWithoutFactor.ringHeroes = false;
	EXPECT_EQ(serializeRetailSkirmishRuleOptions(offWithoutFactor), "RR=0;");

	RetailSkirmishRules parsedOffWithoutFactor;
	EXPECT_TRUE(applyRetailSkirmishRuleOption(parsedOffWithoutFactor, "RR", "0"));
	EXPECT_FALSE(parsedOffWithoutFactor.ringHeroes);
	EXPECT_FALSE(isRetailGameModeActive(parsedOffWithoutFactor, "ringheroes"));

	RetailSkirmishRules lobbyDefault{100, true, false};
	EXPECT_EQ(serializeRetailSkirmishRuleOptions(lobbyDefault), "RF=100;RR=1;RH=0;");

	RetailSkirmishRules lobbyOff{100, false, true};
	EXPECT_EQ(serializeRetailSkirmishRuleOptions(lobbyOff), "RF=100;RR=0;RH=1;");

	RetailSkirmishRules parsedLobbyOff;
	EXPECT_TRUE(applyRetailSkirmishRuleOption(parsedLobbyOff, "RF", "100"));
	EXPECT_TRUE(applyRetailSkirmishRuleOption(parsedLobbyOff, "RR", "0"));
	EXPECT_TRUE(applyRetailSkirmishRuleOption(parsedLobbyOff, "RH", "1"));
	EXPECT_EQ(parsedLobbyOff.commandPointFactor, 100);
	EXPECT_FALSE(parsedLobbyOff.ringHeroes);
	EXPECT_TRUE(parsedLobbyOff.customHeroes);
	EXPECT_FALSE(isRetailGameModeActive(parsedLobbyOff, "ringheroes"));
}
