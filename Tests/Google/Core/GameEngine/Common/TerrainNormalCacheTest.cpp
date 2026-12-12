#include <gtest/gtest.h>

#include "GameClient/TerrainNormalCache.h"
#include "GameLogic/TerrainSampleChanges.h"

#include <cstdint>
#include <vector>

namespace
{
constexpr int Side = 64;

struct Normal
{
	float x = 0.0f;
	float y = 0.0f;
	float z = 0.0f;
};

struct Field
{
	Field()
	{
		changes.resize(Side, Side);
		changes.assign(samples, std::vector<std::uint16_t>(Side * Side, 10).data(), Side * Side);
	}

	std::uint64_t revision() const { return changes.revision(); }
	bool changedNear(float x, float y, std::uint64_t since) const
	{
		const int ix = static_cast<int>(x);
		const int iy = static_cast<int>(y);
		return changes.changedSince(ix - 1, iy - 1, ix + 2, iy + 2, since);
	}
	void getHeightMapHeight(float x, float y, Normal *normal) const
	{
		++computed;
		*normal = {x, y, static_cast<float>(samples[static_cast<int>(y) * Side + static_cast<int>(x)])};
	}
	void set(int x, int y, std::uint16_t value) { changes.set(samples, y * Side + x, value); }

	std::vector<std::uint16_t> samples;
	TerrainSampleChanges changes;
	mutable int computed = 0;
};

Normal normalAt(TerrainNormalCache<Normal> &cache, const Field &field, std::size_t slot, float x, float y)
{
	return cache.at(slot, x, y, field);
}
}

TEST(TerrainNormalCacheTest, ComputesOnceWhileTheFieldIsUnchanged)
{
	Field field;
	TerrainNormalCache<Normal> cache;
	normalAt(cache, field, 0, 5.0f, 5.0f);
	normalAt(cache, field, 1, 40.0f, 40.0f);
	normalAt(cache, field, 0, 5.0f, 5.0f);
	normalAt(cache, field, 1, 40.0f, 40.0f);
	EXPECT_EQ(field.computed, 2);
}

TEST(TerrainNormalCacheTest, RecomputesOnlyTheCellsNearADeformation)
{
	Field field;
	TerrainNormalCache<Normal> cache;
	normalAt(cache, field, 0, 5.0f, 5.0f);
	normalAt(cache, field, 1, 40.0f, 40.0f);
	field.set(5, 5, 3);
	EXPECT_EQ(normalAt(cache, field, 0, 5.0f, 5.0f).z, 3.0f);
	normalAt(cache, field, 1, 40.0f, 40.0f);
	EXPECT_EQ(field.computed, 3);
}

TEST(TerrainNormalCacheTest, SeesADeformationJustAcrossABlockEdge)
{
	Field field;
	TerrainNormalCache<Normal> cache;
	normalAt(cache, field, 0, 14.0f, 14.0f);
	field.set(16, 14, 3);
	normalAt(cache, field, 0, 14.0f, 14.0f);
	EXPECT_EQ(field.computed, 2);
}

TEST(TerrainNormalCacheTest, RecomputesWhenASlotMovesToAnotherPosition)
{
	Field field;
	TerrainNormalCache<Normal> cache;
	normalAt(cache, field, 0, 5.0f, 5.0f);
	EXPECT_EQ(normalAt(cache, field, 0, 6.0f, 5.0f).x, 6.0f);
	EXPECT_EQ(field.computed, 2);
}

TEST(TerrainSampleChangesTest, CopyingTheSameSamplesKeepsTheRevision)
{
	Field field;
	const std::uint64_t before = field.revision();
	const std::vector<std::uint16_t> copy = field.samples;
	field.changes.assign(field.samples, copy.data(), copy.size());
	field.set(1, 1, 10);
	EXPECT_EQ(field.revision(), before);
}

TEST(TerrainSampleChangesTest, CopyingMarksOnlyTheDifferingSample)
{
	Field field;
	const std::uint64_t before = field.revision();
	std::vector<std::uint16_t> copy = field.samples;
	copy[40 * Side + 40] = 1;
	field.changes.assign(field.samples, copy.data(), copy.size());
	EXPECT_TRUE(field.changes.changedSince(40, 40, 40, 40, before));
	EXPECT_FALSE(field.changes.changedSince(0, 0, 8, 8, before));
}

TEST(TerrainSampleChangesTest, ResizingMarksEverything)
{
	Field field;
	const std::uint64_t before = field.revision();
	field.changes.resize(Side, Side);
	EXPECT_TRUE(field.changes.changedSince(0, 0, 0, 0, before));
}
