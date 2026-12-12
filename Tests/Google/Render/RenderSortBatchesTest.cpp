#include "RenderSortBatches.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <limits>
#include <random>

namespace
{

using Render::Join_Sorted;
using Render::SortNode;

TEST(RenderSortBatches, SeparateNodesOfOneKeyJoin)
{
	const std::array nodes{
		SortNode{3, 1, {0, 0, 8, 8}, 0},
		SortNode{2, 2, {0, 0, 8, 8}, 1},
		SortNode{1, 1, {8, 0, 8, 8}, 2},
	};
	const auto batches = Join_Sorted(nodes, 64, 64);
	ASSERT_EQ(batches.size(), 2u);
	EXPECT_EQ(batches[0].key, 1u);
	EXPECT_EQ(batches[0].payloads, (std::vector<std::uint32_t>{0, 2}));
	EXPECT_EQ(batches[1].key, 2u);
	EXPECT_EQ(batches[1].payloads, (std::vector<std::uint32_t>{1}));
}

TEST(RenderSortBatches, OverlappingKeysKeepTheirOrder)
{
	const std::array nodes{
		SortNode{3, 1, {0, 0, 8, 8}, 0},
		SortNode{2, 2, {6, 6, 8, 8}, 1},
		SortNode{1, 1, {12, 12, 8, 8}, 2},
	};
	const auto batches = Join_Sorted(nodes, 64, 64);
	ASSERT_EQ(batches.size(), 3u);
	for (std::size_t i = 0; i < batches.size(); ++i)
	{
		EXPECT_EQ(batches[i].key, nodes[i].key);
		EXPECT_EQ(batches[i].payloads, (std::vector<std::uint32_t>{nodes[i].payload}));
	}
}

TEST(RenderSortBatches, NodesOfOneKeyThatOverlapStayInOrderInsideTheBatch)
{
	const std::array nodes{
		SortNode{2, 1, {0, 0, 8, 8}, 5},
		SortNode{2, 1, {4, 4, 8, 8}, 3},
	};
	const auto batches = Join_Sorted(nodes, 64, 64);
	ASSERT_EQ(batches.size(), 1u);
	EXPECT_EQ(batches[0].payloads, (std::vector<std::uint32_t>{5, 3}));
}

TEST(RenderSortBatches, AParticleRunBetweenTwoMeshesIsNotCrossed)
{
	const std::array nodes{
		SortNode{3, 1, {0, 0, 4, 4}, 0},
		SortNode{2, 99, {0, 0, 64, 64}, 1},
		SortNode{1, 1, {60, 60, 4, 4}, 2},
	};
	const auto batches = Join_Sorted(nodes, 64, 64);
	ASSERT_EQ(batches.size(), 3u);
	EXPECT_EQ(batches[1].key, 99u);
	EXPECT_EQ(batches[2].payloads, (std::vector<std::uint32_t>{2}));
}

TEST(RenderSortBatches, ClipsCoverageWithWideArithmetic)
{
	const std::array nodes{
		SortNode{5, 1, {0, 0, 8, 8}, 0},
		SortNode{4, 2, {-40, -20, 40, 100}, 1},
		SortNode{3, 1, {0, 0, 8, 8}, 2},
		SortNode{2, 3, {-5, -5, std::numeric_limits<std::uint32_t>::max(), 20}, 3},
		SortNode{1, 1, {0, 0, 8, 8}, 4},
	};
	const auto batches = Join_Sorted(nodes, 64, 64);
	ASSERT_EQ(batches.size(), 4u);
	EXPECT_EQ(batches[0].payloads, (std::vector<std::uint32_t>{0, 2}));
	EXPECT_EQ(batches[3].payloads, (std::vector<std::uint32_t>{4}));
}

TEST(RenderSortBatches, JoinedRectanglesBlendLikeStrictOrder)
{
	constexpr int width = 64;
	constexpr int height = 64;
	std::mt19937 random(7);
	std::vector<SortNode> nodes;
	std::vector<unsigned> opacities;
	std::array<unsigned, width * height> strict{};
	std::array<unsigned, width * height> joined{};
	const auto blend = [&](const SortNode &node, auto &pixels) {
		const auto &rect = node.screen;
		const unsigned alpha = opacities[node.payload];
		const unsigned value = 17 + 53 * node.key;
		for (int y = rect.y; y < rect.y + static_cast<int>(rect.height); ++y)
		{
			for (int x = rect.x; x < rect.x + static_cast<int>(rect.width); ++x)
			{
				auto &pixel = pixels[y * width + x];
				pixel = (value * alpha + pixel * (255 - alpha) + 127) / 255;
			}
		}
	};
	for (std::uint32_t i = 0; i < 200; ++i)
	{
		const int x = random() % width;
		const int y = random() % height;
		const auto w = std::min<std::uint32_t>(width - x, 1 + random() % 24);
		const auto h = std::min<std::uint32_t>(height - y, 1 + random() % 24);
		nodes.push_back({float(200 - i), static_cast<std::uint32_t>(random() % 5), {x, y, w, h}, i});
		opacities.push_back(1 + random() % 254);
		blend(nodes.back(), strict);
	}
	const auto batches = Join_Sorted(nodes, width, height);
	ASSERT_LT(batches.size(), nodes.size());
	std::size_t drawn = 0;
	for (const auto &batch : batches)
	{
		for (const auto payload : batch.payloads)
		{
			ASSERT_LT(payload, nodes.size());
			EXPECT_EQ(batch.key, nodes[payload].key);
			blend(nodes[payload], joined);
			++drawn;
		}
	}
	EXPECT_EQ(drawn, nodes.size());
	EXPECT_EQ(joined, strict);
}

using Render::Slice_Sorted_Triangles;
using Render::SortRun;
using Render::SortRunKind;
using Render::SortTriangle;

TEST(RenderSortBatches, SlicesOneParticleSourceAtEveryMeshDepth)
{
	const std::array meshes{
		SortNode{-8, 1, {}, 0},
		SortNode{-4, 1, {}, 1},
	};
	const std::array triangles{
		SortTriangle{-10, 7},
		SortTriangle{-9, 7},
		SortTriangle{-6, 7},
		SortTriangle{-2, 7},
		SortTriangle{-1, 7},
	};
	const std::vector<SortRun> expected{
		{SortRunKind::Triangles, 0, 2},
		{SortRunKind::Mesh, 0, 1},
		{SortRunKind::Triangles, 2, 1},
		{SortRunKind::Mesh, 1, 1},
		{SortRunKind::Triangles, 3, 2},
	};
	EXPECT_EQ(Slice_Sorted_Triangles(meshes, triangles), expected);
}

TEST(RenderSortBatches, MeshTiesKeepSubmissionOrderBeforeTriangles)
{
	const std::array meshes{
		SortNode{-8, 3, {}, 2},
		SortNode{-8, 1, {}, 0},
		SortNode{-2, 2, {}, 1},
	};
	const std::array triangles{
		SortTriangle{-8, 9},
		SortTriangle{-8, 7},
		SortTriangle{-8, 9},
		SortTriangle{-4, 9},
	};
	const std::vector<SortRun> expected{
		{SortRunKind::Mesh, 0, 1},
		{SortRunKind::Mesh, 1, 1},
		{SortRunKind::Triangles, 0, 1},
		{SortRunKind::Triangles, 1, 1},
		{SortRunKind::Triangles, 2, 2},
		{SortRunKind::Mesh, 2, 1},
	};
	EXPECT_EQ(Slice_Sorted_Triangles(meshes, triangles), expected);
}

TEST(RenderSortBatches, KeepsRunsWhenOneStreamIsEmpty)
{
	const std::array meshes{SortNode{-2, 1, {}, 0}};
	const std::array triangles{
		SortTriangle{-2, 4},
		SortTriangle{-1, 4},
		SortTriangle{-1, 5},
	};
	EXPECT_TRUE(Slice_Sorted_Triangles({}, {}).empty());
	EXPECT_EQ(Slice_Sorted_Triangles(meshes, {}), (std::vector<SortRun>{{SortRunKind::Mesh, 0, 1}}));
	EXPECT_EQ(Slice_Sorted_Triangles({}, triangles),
		(std::vector<SortRun>{{SortRunKind::Triangles, 0, 2}, {SortRunKind::Triangles, 2, 1}}));
}

}
