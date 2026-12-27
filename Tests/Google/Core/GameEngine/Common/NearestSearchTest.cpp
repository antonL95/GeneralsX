#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

#include "GameLogic/NearestSearch.h"

namespace
{
struct Body
{
	int id;
	int ring;
	float distance;
};

struct Search
{
	float range;
	int rangeRing;
	NearestSearchReach reach;
	float bothBodies;
};

constexpr int Nobody = 0;
constexpr int Man = 1;
constexpr int Troll = 2;
constexpr float CellSize = 40.0f;
constexpr float ManAndBarracks = 80.0f;

struct Choice
{
	float best;
	int chosen = Nobody;

	void consider(NearestSearch& search, const Body& body)
	{
		if (body.distance >= best)
			return;
		chosen = body.id;
		best = body.distance;
		search.found(body.ring, [&] { return best; });
	}
};

int walked(const std::vector<Body>& bodies, const Search& asked, int* rings = nullptr)
{
	Choice choice{asked.range};
	NearestSearch search(asked.rangeRing, asked.reach, asked.bothBodies, CellSize);
	int ring = 0;
	for (; ring <= search.lastRing(); ++ring)
	{
		for (const Body& body : bodies)
		{
			if (body.ring == ring)
				choice.consider(search, body);
		}
	}
	if (rings)
		*rings = ring;
	return choice.chosen;
}

int listed(std::vector<Body> bodies, const Search& asked)
{
	std::stable_sort(bodies.begin(), bodies.end(), [](const Body& a, const Body& b) { return a.ring < b.ring; });
	Choice choice{asked.range};
	NearestSearch search(asked.rangeRing, asked.reach, asked.bothBodies, CellSize);
	for (auto body = bodies.begin(); body != bodies.end() && body->ring <= search.lastRing(); ++body)
		choice.consider(search, *body);
	return choice.chosen;
}

void expectChosen(int expected, const std::vector<Body>& bodies, NearestSearchReach reach)
{
	const Search asked{175.0f, 5, reach, ManAndBarracks};
	EXPECT_EQ(walked(bodies, asked), expected);
	EXPECT_EQ(listed(bodies, asked), expected);
}

void expectNearest(int expected, const std::vector<Body>& bodies)
{
	expectChosen(expected, bodies, NearestSearchReach::WholeRange);
	expectChosen(expected, bodies, NearestSearchReach::Nearest);
}

class Battlefield
{
public:
	static constexpr float OwnRadius = 8.0f;
	static constexpr float FarthestWall = 72.0f;
	static constexpr float LongestMove = 25.0f;
	static constexpr float BothBodies = OwnRadius + FarthestWall + LongestMove;

	explicit Battlefield(unsigned seed) : m_random(seed), m_x(between(1000.0f, 2000.0f)), m_y(between(1000.0f, 2000.0f))
	{
		const int count = 1 + static_cast<int>(between(0.0f, 12.0f));
		const float spread = between(60.0f, 900.0f);
		for (int id = 1; id <= count; ++id)
			m_bodies.push_back(body(id, spread));
	}

	const std::vector<Body>& bodies() const { return m_bodies; }

private:
	float between(float low, float high)
	{
		return low + (high - low) * static_cast<float>(m_random()) / static_cast<float>(std::mt19937::max());
	}

	Body body(int id, float spread)
	{
		const float cellsX = m_x + between(-spread, spread);
		const float cellsY = m_y + between(-spread, spread);
		const float wall = between(0.0f, 1.0f) < 0.3f ? FarthestWall : between(5.0f, 20.0f);
		const float heading = between(0.0f, 6.28f);
		const float moved = between(0.0f, LongestMove);
		const float x = cellsX + moved * std::cos(heading);
		const float y = cellsY + moved * std::sin(heading);
		const float gap = std::hypot(x - m_x, y - m_y) - OwnRadius - wall;
		return {id, ringOf(cellsX, cellsY), std::max(gap, 0.0f)};
	}

	int ringOf(float x, float y) const
	{
		const auto cellsApart = [](float a, float b)
		{
			return std::max(std::abs(std::floor(a / CellSize) - std::floor(b / CellSize)) - 1.0f, 0.0f);
		};
		return static_cast<int>(std::ceil(std::hypot(cellsApart(x, m_x), cellsApart(y, m_y))));
	}

	std::mt19937 m_random;
	float m_x;
	float m_y;
	std::vector<Body> m_bodies;
};

int wrongChoices(NearestSearchReach reach, float bothBodies)
{
	constexpr float wholeMap = 9999.9f;
	constexpr int lastRingOfMap = 250;
	int wrong = 0;
	for (unsigned seed = 1; seed <= 50000; ++seed)
	{
		const Battlefield field(seed);
		const int nearest = walked(field.bodies(), {wholeMap, lastRingOfMap, NearestSearchReach::WholeRange, bothBodies});
		const Search asked{wholeMap, lastRingOfMap, reach, bothBodies};
		wrong += walked(field.bodies(), asked) != nearest || listed(field.bodies(), asked) != nearest;
	}
	return wrong;
}
}

TEST(NearestSearch, ANearerManOneRingFurtherIsTaken)
{
	expectNearest(Man, {{Troll, 3, 164.4f}, {Man, 4, 144.4f}});
}

TEST(NearestSearch, ANearerManInTheInnerRingIsTaken)
{
	expectNearest(Man, {{Man, 3, 144.4f}, {Troll, 4, 164.4f}});
}

TEST(NearestSearch, ANearerWallTwoRingsFurtherIsTaken)
{
	expectNearest(Man, {{Troll, 2, 120.0f}, {Man, 4, 90.0f}});
}

TEST(NearestSearch, AManBehindTheNearWallOfABarracksDoesNotWin)
{
	constexpr int soldier = 3;
	constexpr int barracks = 4;
	expectNearest(barracks, {{soldier, 1, 60.0f}, {barracks, 3, 20.0f}});
}

TEST(NearestSearch, OfTwoEquallyNearTheFirstVisitedStays)
{
	expectNearest(Troll, {{Troll, 3, 150.0f}, {Man, 3, 150.0f}});
	expectNearest(Man, {{Man, 3, 150.0f}, {Troll, 3, 150.0f}});
	expectNearest(Troll, {{Man, 4, 150.0f}, {Troll, 3, 150.0f}});
}

TEST(NearestSearch, NobodyBeyondTheRange)
{
	expectNearest(Nobody, {{Man, 5, 176.0f}});
}

TEST(NearestSearch, OtherSearchesStillEndInTheRingOfTheFirstFind)
{
	expectChosen(Troll, {{Troll, 3, 164.4f}, {Man, 4, 144.4f}}, NearestSearchReach::FirstRingFound);
	expectChosen(Man, {{Troll, 3, 164.4f}, {Man, 3, 144.4f}}, NearestSearchReach::FirstRingFound);
}

TEST(NearestSearch, StoppingEarlyNeverMissesANearerBody)
{
	EXPECT_EQ(wrongChoices(NearestSearchReach::Nearest, Battlefield::BothBodies), 0);
}

TEST(NearestSearch, StoppingWithoutTheReachOfTheBodiesMissesSome)
{
	EXPECT_GT(wrongChoices(NearestSearchReach::Nearest, 0.0f), 0);
	EXPECT_GT(wrongChoices(NearestSearchReach::FirstRingFound, 0.0f), 0);
}

TEST(NearestSearch, AHunterStopsSoonAfterANearEnemy)
{
	int rings = 0;
	EXPECT_EQ(walked({{Man, 1, 30.0f}}, {9999.9f, 250, NearestSearchReach::Nearest, ManAndBarracks}, &rings), Man);
	EXPECT_EQ(rings, 4);
}

TEST(NearestSearch, AHunterWithoutEnemiesWalksTheWholeMap)
{
	int rings = 0;
	EXPECT_EQ(walked({}, {9999.9f, 250, NearestSearchReach::Nearest, ManAndBarracks}, &rings), Nobody);
	EXPECT_EQ(rings, 251);
}

TEST(FarthestBodyReach, MovesCountUntilTheCellsAreFilledAgain)
{
	FarthestBodyReach reach;
	reach.noteFilled(72.0f);
	reach.noteFilled(10.0f);
	EXPECT_EQ(reach.get(), 72.0f);
	reach.noteMoved(95.0f);
	reach.noteMoved(12.0f);
	EXPECT_EQ(reach.get(), 95.0f);
	reach.forgetMoves();
	EXPECT_EQ(reach.get(), 72.0f);
	reach.reset();
	EXPECT_EQ(reach.get(), 0.0f);
}
