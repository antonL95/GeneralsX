#include <gtest/gtest.h>

#include "projectioncache.h"

#include <array>
#include <cstddef>
#include <span>

namespace
{
struct Projector
{
	std::byte value;
	int runs = 0;
	std::array<std::byte, 8> out{};

	bool fill(ProjectionCache &cache, const ProjectionKey &key)
	{
		return cache.fill(key, out, [this] {
			++runs;
			out.fill(value);
		});
	}
};
}

TEST(ProjectionCacheTest, ReusesTheStoredVerticesAfterTheSameKeyWasSeenTwice)
{
	ProjectionCache cache;
	Projector projector{std::byte{7}};
	const ProjectionKey key;
	EXPECT_FALSE(projector.fill(cache, key));
	EXPECT_FALSE(projector.fill(cache, key));
	projector.out.fill(std::byte{0});
	EXPECT_TRUE(projector.fill(cache, key));
	EXPECT_EQ(projector.runs, 2);
	EXPECT_EQ(projector.out[5], std::byte{7});
}

TEST(ProjectionCacheTest, ProjectsAgainWhenAnyPartOfTheKeyChanges)
{
	ProjectionCache cache;
	Projector projector{std::byte{1}};
	ProjectionKey key;
	for (int i = 0; i < 3; ++i)
		projector.fill(cache, key);
	const auto expectMiss = [&](const ProjectionKey &changed) {
		EXPECT_FALSE(projector.fill(cache, changed));
	};
	ProjectionKey changed = key;
	changed.values[0] = 1;
	expectMiss(changed);
	changed.pose = 2;
	expectMiss(changed);
	changed.geometry = &cache;
	expectMiss(changed);
	changed.uv = &cache;
	expectMiss(changed);
}

TEST(ProjectionCacheTest, DoesNotCopyOutAStoredResultOfAnotherSize)
{
	ProjectionCache cache;
	Projector projector{std::byte{3}};
	const ProjectionKey key;
	for (int i = 0; i < 3; ++i)
		projector.fill(cache, key);
	std::array<std::byte, 4> shorter{};
	int runs = 0;
	EXPECT_FALSE(cache.fill(key, shorter, [&] { ++runs; }));
	EXPECT_EQ(runs, 1);
}
