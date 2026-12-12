#include <gtest/gtest.h>

#include <vector>

#include "WW3D2/RenderMeshGroups.h"
#include "WW3D2/RenderStateSnapshot.h"

namespace
{
struct Setup
{
	int builds = 0;
};

using Table = Render::FirstSeenTable<std::vector<std::uint64_t>, Setup, Render::WordHash>;

struct Frame
{
	Table table;
	int drawCalls = 0;

	void draw(const std::vector<std::uint64_t> &key)
	{
		if (!table.Find(key))
		{
			Setup setup;
			++setup.builds;
			table.Insert(key, setup);
		}
	}
};
}

TEST(RenderMeshGroups, TwoIdenticalDrawablesBuildTheStateOnce)
{
	Frame frame;
	frame.draw({1, 2, 3});
	frame.draw({1, 2, 3});
	ASSERT_EQ(frame.table.Size(), 1u);
	EXPECT_EQ(frame.table[0].members, 2u);
	EXPECT_EQ(frame.table[0].state.builds, 1);
}

TEST(RenderMeshGroups, GroupsKeepFirstAppearanceOrder)
{
	Frame frame;
	frame.draw({9});
	frame.draw({4});
	frame.draw({9});
	frame.draw({7});
	frame.draw({4});
	ASSERT_EQ(frame.table.Size(), 3u);
	EXPECT_EQ(frame.table[0].key, (std::vector<std::uint64_t>{9}));
	EXPECT_EQ(frame.table[1].key, (std::vector<std::uint64_t>{4}));
	EXPECT_EQ(frame.table[2].key, (std::vector<std::uint64_t>{7}));
	EXPECT_EQ(frame.table[0].members, 2u);
	EXPECT_EQ(frame.table[2].members, 1u);
}

TEST(RenderMeshGroups, KeysThatDifferInOneWordAreSeparateGroups)
{
	Frame frame;
	frame.draw({1, 2, 3});
	frame.draw({1, 2, 4});
	frame.draw({1, 2});
	EXPECT_EQ(frame.table.Size(), 3u);
}

TEST(RenderMeshGroups, ClearForgetsEveryGroup)
{
	Frame frame;
	frame.draw({1});
	frame.table.Clear();
	EXPECT_EQ(frame.table.Size(), 0u);
	frame.draw({1});
	EXPECT_EQ(frame.table[0].members, 1u);
}

TEST(RenderMeshGroups, RecycledEntriesKeepTheirStorageAcrossFramesAndGrowth)
{
	Render::FirstSeenTable<std::vector<std::uint64_t>, std::vector<int>, Render::WordHash> table;
	table.Recycle({0}).state.assign(32, 7);
	const int *storage = table[0].state.data();
	table.Clear();
	for (std::uint64_t i = 0; i < 500; ++i)
	{
		ASSERT_EQ(table.Find({i << 40}), nullptr);
		table.Recycle({i << 40});
	}
	ASSERT_EQ(table.Size(), 500u);
	for (std::uint64_t i = 0; i < 500; ++i)
	{
		const auto *entry = table.Find({i << 40});
		ASSERT_NE(entry, nullptr);
		EXPECT_EQ(entry->key, (std::vector<std::uint64_t>{i << 40}));
	}
	EXPECT_EQ(table[0].state.data(), storage);
}

TEST(RenderMeshGroups, StateBlockVersionChangesOnlyWhenAValueChanges)
{
	Render::StateBlock block;
	const auto start = block.Version();
	block.Set(3, 5u);
	const auto first = block.Version();
	EXPECT_NE(first, start);
	block.Set(3, 5u);
	EXPECT_EQ(block.Version(), first);
	block.Set(3, 6u);
	EXPECT_NE(block.Version(), first);
}
