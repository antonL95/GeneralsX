#include <gtest/gtest.h>
#include <vector>

#include "GameLogic/HordeDecisions.h"

namespace
{
struct Decisions
{
	bool placesChanged = true;
	std::vector<unsigned int> walkers{7, 9};
	bool marchHasStepped = false;
	RestOrder rest;
};

std::vector<unsigned char> bytesOf(Decisions decisions)
{
	std::vector<unsigned char> bytes;
	visitHordeDecisions(decisions.placesChanged, decisions.walkers, decisions.marchHasStepped, decisions.rest, [&](auto& value) {
		const auto* first = reinterpret_cast<const unsigned char*>(&value);
		bytes.insert(bytes.end(), first, first + sizeof(value));
	});
	return bytes;
}
}

TEST(HordeDecisionsTest, OneWalkerMoreOrLessChangesTheChecksum)
{
	const Decisions base;
	Decisions other = base;
	EXPECT_EQ(bytesOf(base), bytesOf(other));
	other.walkers = {7};
	EXPECT_NE(bytesOf(base), bytesOf(other));
	other.walkers = {7, 10};
	EXPECT_NE(bytesOf(base), bytesOf(other));
	other = base;
	other.placesChanged = false;
	EXPECT_NE(bytesOf(base), bytesOf(other));
}

TEST(HordeDecisionsTest, TheFirstStepOfAMarchChangesTheChecksum)
{
	const Decisions base;
	Decisions other = base;
	other.marchHasStepped = true;
	EXPECT_NE(bytesOf(base), bytesOf(other));
}

TEST(HordeDecisionsTest, ThePathRequestOfASeparateMoveChangesTheChecksum)
{
	const Decisions base;
	Decisions other = base;
	other.rest.request = RestOrder::PathRequest::Accepted;
	EXPECT_NE(bytesOf(base), bytesOf(other));
	other = base;
	other.rest.requestFrame = 40;
	EXPECT_NE(bytesOf(base), bytesOf(other));
	other = base;
	other.rest.orderFrame = 40;
	EXPECT_NE(bytesOf(base), bytesOf(other));
	other = base;
	other.rest.requested.x = 1.0f;
	EXPECT_NE(bytesOf(base), bytesOf(other));
	other = base;
	other.rest.requested.y = 1.0f;
	EXPECT_NE(bytesOf(base), bytesOf(other));
}
