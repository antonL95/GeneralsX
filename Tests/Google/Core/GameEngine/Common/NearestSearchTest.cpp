#include <gtest/gtest.h>

#include <algorithm>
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

constexpr int Nobody = 0;
constexpr int Man = 1;
constexpr int Troll = 2;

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
		search.found(body.ring);
	}
};

int walked(const std::vector<Body>& bodies, float range, int rangeRing, NearestSearchReach reach)
{
	Choice choice{range};
	NearestSearch search(rangeRing, reach);
	for (int ring = 0; ring <= search.lastRing(); ++ring)
	{
		for (const Body& body : bodies)
		{
			if (body.ring == ring)
				choice.consider(search, body);
		}
	}
	return choice.chosen;
}

int listed(std::vector<Body> bodies, float range, int rangeRing, NearestSearchReach reach)
{
	std::stable_sort(bodies.begin(), bodies.end(), [](const Body& a, const Body& b) { return a.ring < b.ring; });
	Choice choice{range};
	NearestSearch search(rangeRing, reach);
	for (auto body = bodies.begin(); body != bodies.end() && body->ring <= search.lastRing(); ++body)
		choice.consider(search, *body);
	return choice.chosen;
}

void expectChosen(int expected, const std::vector<Body>& bodies, NearestSearchReach reach = NearestSearchReach::WholeRange)
{
	EXPECT_EQ(walked(bodies, 175.0f, 5, reach), expected);
	EXPECT_EQ(listed(bodies, 175.0f, 5, reach), expected);
}
}

TEST(NearestSearch, ANearerManOneRingFurtherIsTaken)
{
	expectChosen(Man, {{Troll, 3, 164.4f}, {Man, 4, 144.4f}});
}

TEST(NearestSearch, ANearerManInTheInnerRingIsTaken)
{
	expectChosen(Man, {{Man, 3, 144.4f}, {Troll, 4, 164.4f}});
}

TEST(NearestSearch, ANearerWallTwoRingsFurtherIsTaken)
{
	expectChosen(Man, {{Troll, 2, 120.0f}, {Man, 4, 90.0f}});
}

TEST(NearestSearch, AManBehindTheNearWallOfABarracksDoesNotWin)
{
	constexpr int soldier = 3;
	constexpr int barracks = 4;
	expectChosen(barracks, {{soldier, 1, 60.0f}, {barracks, 3, 20.0f}});
}

TEST(NearestSearch, OfTwoEquallyNearTheFirstVisitedStays)
{
	expectChosen(Troll, {{Troll, 3, 150.0f}, {Man, 3, 150.0f}});
	expectChosen(Man, {{Man, 3, 150.0f}, {Troll, 3, 150.0f}});
	expectChosen(Troll, {{Man, 4, 150.0f}, {Troll, 3, 150.0f}});
}

TEST(NearestSearch, NobodyBeyondTheRange)
{
	expectChosen(Nobody, {{Man, 5, 176.0f}});
}

TEST(NearestSearch, OtherSearchesStillEndInTheRingOfTheFirstFind)
{
	expectChosen(Troll, {{Troll, 3, 164.4f}, {Man, 4, 144.4f}}, NearestSearchReach::FirstRingFound);
	expectChosen(Man, {{Troll, 3, 164.4f}, {Man, 3, 144.4f}}, NearestSearchReach::FirstRingFound);
}
