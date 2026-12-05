#include <gtest/gtest.h>

#include "Lib/BaseType.h"
#include "Common/RandomValue.h"
#include "GameLogic/LogicRandomValue.h"

TEST(MoodAttackRandom, JitterDrawIncludesBothBounds)
{
	const GameLogicRandomState saved = getGameLogicRandomState();
	const auto draw = [](Int low, Int high, UnsignedInt nextRaw) {
		GameLogicRandomState seed{};
		seed.words[5] = nextRaw;
		setGameLogicRandomState(seed);
		return GameLogicRandomValue(low, high);
	};

	const Int shortIntervalLow = draw(-3, 3, 0);
	const Int shortIntervalHigh = draw(-3, 3, 6);
	const Int longIntervalLow = draw(-9, 9, 0);
	const Int longIntervalHigh = draw(-9, 9, 18);
	setGameLogicRandomState(saved);

	EXPECT_EQ(shortIntervalLow, -3);
	EXPECT_EQ(shortIntervalHigh, 3);
	EXPECT_EQ(longIntervalLow, -9);
	EXPECT_EQ(longIntervalHigh, 9);
}
