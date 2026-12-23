#include <gtest/gtest.h>

#include "GameLogic/ObjectCreationUpgradeRules.h"

TEST(ObjectCreationUpgradeRules, InactiveBodyCanProduceUntilSold)
{
	EXPECT_FALSE(ObjectCreationUpgradeRules::stopsProducer(true, true, false));
	EXPECT_TRUE(ObjectCreationUpgradeRules::stopsProducer(true, true, true));
}

TEST(ObjectCreationUpgradeRules, DeadOrSoldActiveProducerStops)
{
	EXPECT_FALSE(ObjectCreationUpgradeRules::stopsProducer(false, false, false));
	EXPECT_TRUE(ObjectCreationUpgradeRules::stopsProducer(true, false, false));
	EXPECT_TRUE(ObjectCreationUpgradeRules::stopsProducer(false, false, true));
}
