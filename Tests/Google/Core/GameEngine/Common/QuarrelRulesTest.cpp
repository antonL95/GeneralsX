#include "GameLogic/QuarrelRules.h"

#include <cmath>
#include <utility>

#include <gtest/gtest.h>

namespace
{
const auto testSqrt = [](float value) { return std::sqrt(value); };

const std::vector<QuarrelRules::Spot> square = {
	{11, -100.0f, 0.0f}, {12, 100.0f, 0.0f}, {13, 0.0f, 0.0f}, {14, 0.0f, 100.0f}, {15, 0.0f, -100.0f}};
}

TEST(QuarrelRulesTest, RingsTheMemberNearestTheMiddle)
{
	std::vector<std::pair<int, int>> draws;
	const auto ring = QuarrelRules::ring(square, [&](int low, int high)
	{
		draws.push_back({low, high});
		return draws.size() == 1 ? 2 : high - 4;
	}, testSqrt);

	EXPECT_EQ(ring.center, 2);
	EXPECT_EQ(ring.partner, 3);
	const std::vector<std::pair<int, int>> expected = {{0, 3}, {50, 59}, {50, 59}, {50, 59}};
	EXPECT_EQ(draws, expected);
	ASSERT_EQ(ring.places.size(), 4u);
	EXPECT_EQ(ring.places[0].member, 0);
	EXPECT_FLOAT_EQ(ring.places[0].x, -55.0f);
	EXPECT_FLOAT_EQ(ring.places[0].y, 0.0f);
	EXPECT_EQ(ring.places[2].member, 3);
	EXPECT_FLOAT_EQ(ring.places[2].x, 0.0f);
	EXPECT_FLOAT_EQ(ring.places[2].y, 20.0f);
	EXPECT_FLOAT_EQ(ring.places[3].y, -55.0f);
}

TEST(QuarrelRulesTest, FewerThanThreeMembersDrawNothing)
{
	int draws = 0;
	const std::vector<QuarrelRules::Spot> pair = {{1, 0.0f, 0.0f}, {2, 10.0f, 0.0f}};
	const auto ring = QuarrelRules::ring(pair, [&](int low, int) { ++draws; return low; }, testSqrt);
	EXPECT_EQ(ring.center, -1);
	EXPECT_TRUE(ring.places.empty());
	EXPECT_EQ(draws, 0);
}

TEST(QuarrelRulesTest, AnEmotionWithoutARingKeepsFormationGoals)
{
	EXPECT_FALSE(QuarrelRules::hasRing(0, 0));
	EXPECT_FALSE(QuarrelRules::hasRing(11, 0));
	EXPECT_TRUE(QuarrelRules::hasRing(11, 12));
}

TEST(QuarrelRulesTest, LosingEitherDuelistEndsOnlyAnExistingRing)
{
	for (unsigned missing : {11u, 12u, 13u})
	{
		auto livingMember = [missing](unsigned id) { return id != missing; };
		EXPECT_EQ(missing != 13, QuarrelRules::lostParticipant(11u, 12u, livingMember));
		EXPECT_FALSE(QuarrelRules::lostParticipant(0u, 0u, livingMember));
	}
}

TEST(QuarrelRulesTest, OnlyAcceptedFormationChangesEndTheQuarrel)
{
	int ends = 0;
	auto end = [&] { ++ends; };
	EXPECT_FALSE(QuarrelRules::beginFormationChange(false, false, true, end));
	EXPECT_FALSE(QuarrelRules::beginFormationChange(false, true, false, end));
	EXPECT_EQ(0, ends);
	EXPECT_TRUE(QuarrelRules::beginFormationChange(false, true, true, end));
	EXPECT_EQ(1, ends);
	EXPECT_TRUE(QuarrelRules::beginFormationChange(true, false, true, end));
	EXPECT_EQ(2, ends);
}
