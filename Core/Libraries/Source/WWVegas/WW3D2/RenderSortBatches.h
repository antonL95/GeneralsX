#pragma once

#include "RenderDevice.h"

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

}
