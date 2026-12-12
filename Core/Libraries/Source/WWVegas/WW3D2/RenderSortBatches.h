#pragma once

#include "RenderDevice.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace Render
{

struct SortNode
{
	float depth;
	std::uint32_t key;
	ScissorRect screen;
	std::uint32_t payload;
};

struct SortBatch
{
	std::uint32_t key;
	std::vector<std::uint32_t> payloads;
};

std::vector<SortBatch> Join_Sorted(std::span<const SortNode> backToFront, std::uint32_t width, std::uint32_t height);

struct SortTriangle
{
	float depth;
	std::uint32_t source;
};

enum class SortRunKind : std::uint8_t
{
	Mesh,
	Triangles,
};

struct SortRun
{
	SortRunKind kind;
	std::size_t first;
	std::size_t count;

	bool operator==(const SortRun &) const = default;
};

std::vector<SortRun> Slice_Sorted_Triangles(std::span<const SortNode> meshes, std::span<const SortTriangle> triangles);

}
