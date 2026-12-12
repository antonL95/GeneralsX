#include "RenderSortBatches.h"

#include <algorithm>
#include <array>
#include <unordered_map>

namespace Render
{

namespace
{

constexpr std::size_t GridSize = 32;

struct TileRange
{
	std::size_t first = 0;
	std::size_t end = 0;
};

TileRange Covered_Tiles(std::int32_t origin, std::uint32_t extent, std::uint32_t size)
{
	const auto first = std::max<std::int64_t>(0, origin);
	const auto end = std::min<std::int64_t>(size, std::int64_t{origin} + extent);
	if (first >= end)
		return {};

	return {
		static_cast<std::size_t>(first * GridSize / size),
		static_cast<std::size_t>((end - 1) * GridSize / size + 1),
	};
}

}

std::vector<SortBatch> Join_Sorted(std::span<const SortNode> backToFront, std::uint32_t width, std::uint32_t height)
{
	std::array<std::size_t, GridSize * GridSize> last{};
	std::unordered_map<std::uint32_t, std::vector<std::size_t>> batchesByKey;
	std::vector<SortBatch> batches;
	for (const SortNode &node : backToFront)
	{
		const TileRange columns = Covered_Tiles(node.screen.x, node.screen.width, width);
		const TileRange rows = Covered_Tiles(node.screen.y, node.screen.height, height);
		std::size_t floor = 0;
		for (std::size_t y = rows.first; y < rows.end; ++y)
		{
			for (std::size_t x = columns.first; x < columns.end; ++x)
				floor = std::max(floor, last[y * GridSize + x]);
		}

		auto &matching = batchesByKey[node.key];
		const auto candidate = std::lower_bound(matching.begin(), matching.end(), floor);
		std::size_t batch = batches.size();
		if (candidate == matching.end())
		{
			batches.push_back({node.key, {}});
			matching.push_back(batch);
		}
		else
		{
			batch = *candidate;
		}

		batches[batch].payloads.push_back(node.payload);
		for (std::size_t y = rows.first; y < rows.end; ++y)
		{
			for (std::size_t x = columns.first; x < columns.end; ++x)
				last[y * GridSize + x] = batch;
		}
	}
	return batches;
}

std::vector<SortRun> Slice_Sorted_Triangles(std::span<const SortNode> meshes, std::span<const SortTriangle> triangles)
{
	std::vector<SortRun> runs;
	std::size_t mesh = 0;
	std::size_t triangle = 0;
	const auto triangleBeforeMesh = [&] {
		return triangle < triangles.size() && (mesh == meshes.size() || triangles[triangle].depth < meshes[mesh].depth);
	};
	while (mesh < meshes.size() || triangle < triangles.size())
	{
		if (!triangleBeforeMesh())
		{
			runs.push_back({SortRunKind::Mesh, mesh++, 1});
			continue;
		}

		const std::size_t first = triangle++;
		while (triangleBeforeMesh() && triangles[triangle].source == triangles[first].source)
			++triangle;
		runs.push_back({SortRunKind::Triangles, first, triangle - first});
	}
	return runs;
}

}
