#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

#include "GameLogic/ThreatValueKernel.h"

using ThreatValueKernel::Cache;

namespace
{
std::uint32_t directWeight(int dx, int dy, int radius, std::uint32_t value)
{
	const float center = 0.0f;
	const float distance = std::sqrt(std::pow(static_cast<float>(dx) - center, 2.0f) + std::pow(static_cast<float>(dy) - center, 2.0f));
	float mul = 1.0f - distance / static_cast<float>(radius + 1);
	if (mul < 0.0f)
		mul = 0.0f;
	else if (mul > 1.0f)
		mul = 1.0f;
	return static_cast<std::uint32_t>(static_cast<float>(value) * mul);
}

struct Grid
{
	int width = 40;
	int height = 30;
	std::vector<std::uint32_t> cells = std::vector<std::uint32_t>(static_cast<std::size_t>(40 * 30), 0u);

	void apply(int cx, int cy, int radius, std::uint32_t value, bool add, const std::uint32_t* kernel)
	{
		for (int y = cy - radius; y <= cy + radius; ++y)
		{
			if (y < 0 || y >= height)
				continue;
			for (int x = cx - radius; x <= cx + radius; ++x)
			{
				if (x < 0 || x >= width)
					continue;
				const int dx = x - cx;
				const int dy = y - cy;
				const std::uint32_t w = kernel && ThreatValueKernel::inRange(radius, dx, dy)
					? kernel[ThreatValueKernel::index(radius, dx, dy)]
					: directWeight(dx, dy, radius, value);
				std::uint32_t& cell = cells[static_cast<std::size_t>(y * width + x)];
				cell = add ? cell + w : cell - w;
			}
		}
	}
};
}

TEST(ThreatValueKernel, TableEqualsDirectForEveryOffset)
{
	for (int radius = 1; radius <= Cache::kMaxRadius; ++radius)
	{
		Cache cache;
		for (std::uint32_t value : {0u, 1u, 7u, 150u, 1200u, 99999u, 16777217u, 4000000000u})
		{
			const std::uint32_t* table = cache.find(radius, value, [&](int dx, int dy) { return directWeight(dx, dy, radius, value); });
			ASSERT_NE(table, nullptr);
			for (int dy = -radius; dy <= radius; ++dy)
				for (int dx = -radius; dx <= radius; ++dx)
					EXPECT_EQ(table[ThreatValueKernel::index(radius, dx, dy)], directWeight(dx, dy, radius, value));
		}
	}
}

TEST(ThreatValueKernel, SameKeyReturnsSameTable)
{
	Cache cache;
	int builds = 0;
	auto weight = [&](int dx, int dy) { ++builds; return directWeight(dx, dy, 3, 100u); };
	const std::uint32_t* first = cache.find(3, 100u, weight);
	const int afterFirst = builds;
	cache.find(4, 100u, [&](int dx, int dy) { return directWeight(dx, dy, 4, 100u); });
	EXPECT_EQ(cache.find(3, 100u, weight), first);
	EXPECT_EQ(builds, afterFirst);
	EXPECT_EQ(cache.size(), 2u);
}

TEST(ThreatValueKernel, ValueKeyIsExact)
{
	Cache cache;
	const std::uint32_t* a = cache.find(5, 16777216u, [&](int dx, int dy) { return directWeight(dx, dy, 5, 16777216u); });
	const std::uint32_t* b = cache.find(5, 16777217u, [&](int dx, int dy) { return directWeight(dx, dy, 5, 16777217u); });
	EXPECT_NE(a, b);
	EXPECT_EQ(cache.size(), 2u);
}

TEST(ThreatValueKernel, FallsBackOutsideBounds)
{
	Cache cache;
	auto none = [](int, int) { return 0u; };
	EXPECT_EQ(cache.find(Cache::kMaxRadius + 1, 10u, none), nullptr);
	EXPECT_EQ(cache.find(-1, 10u, none), nullptr);
	for (std::uint32_t v = 0; v < Cache::kMaxKeys; ++v)
		ASSERT_NE(cache.find(1, v, none), nullptr);
	EXPECT_EQ(cache.find(1, 1000000u, none), nullptr);
	EXPECT_NE(cache.find(1, 5u, none), nullptr);
	EXPECT_EQ(cache.size(), Cache::kMaxKeys);
}

TEST(ThreatValueKernel, RandomAddRemoveMatchesDirect)
{
	Cache cache;
	Grid direct;
	Grid tabled;
	Grid mixed;
	std::mt19937 rng(1837);
	struct Placed { int x, y, radius; std::uint32_t value; };
	std::vector<Placed> placed;
	for (int step = 0; step < 4000; ++step)
	{
		if (!placed.empty() && rng() % 3 == 0)
		{
			const std::size_t i = rng() % placed.size();
			const Placed p = placed[i];
			placed.erase(placed.begin() + static_cast<std::ptrdiff_t>(i));
			direct.apply(p.x, p.y, p.radius, p.value, false, nullptr);
			tabled.apply(p.x, p.y, p.radius, p.value, false, cache.find(p.radius, p.value, [&](int dx, int dy) { return directWeight(dx, dy, p.radius, p.value); }));
			mixed.apply(p.x, p.y, p.radius, p.value, false, step % 2 ? nullptr : cache.find(p.radius, p.value, [&](int dx, int dy) { return directWeight(dx, dy, p.radius, p.value); }));
		}
		else
		{
			const Placed p{static_cast<int>(rng() % 50) - 5, static_cast<int>(rng() % 40) - 5, static_cast<int>(rng() % 12) + 1, static_cast<std::uint32_t>(rng() % 2000)};
			placed.push_back(p);
			direct.apply(p.x, p.y, p.radius, p.value, true, nullptr);
			tabled.apply(p.x, p.y, p.radius, p.value, true, cache.find(p.radius, p.value, [&](int dx, int dy) { return directWeight(dx, dy, p.radius, p.value); }));
			mixed.apply(p.x, p.y, p.radius, p.value, true, step % 3 ? cache.find(p.radius, p.value, [&](int dx, int dy) { return directWeight(dx, dy, p.radius, p.value); }) : nullptr);
		}
		ASSERT_EQ(tabled.cells, direct.cells) << "step " << step;
		ASSERT_EQ(mixed.cells, direct.cells) << "step " << step;
	}
	for (const Placed& p : placed)
	{
		direct.apply(p.x, p.y, p.radius, p.value, false, nullptr);
		tabled.apply(p.x, p.y, p.radius, p.value, false, cache.find(p.radius, p.value, [&](int dx, int dy) { return directWeight(dx, dy, p.radius, p.value); }));
	}
	EXPECT_EQ(direct.cells, std::vector<std::uint32_t>(direct.cells.size(), 0u));
	EXPECT_EQ(tabled.cells, direct.cells);
}
