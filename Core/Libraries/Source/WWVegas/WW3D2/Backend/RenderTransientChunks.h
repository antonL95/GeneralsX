#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace Render
{
constexpr std::uint32_t TransientFirstChunkBytes = 1u << 20;
constexpr std::uint32_t TransientLargestChunkBytes = 8u << 20;

constexpr std::uint32_t Transient_Chunk_Bytes(std::size_t chunksHeld, std::uint32_t request)
{
	std::uint32_t grown = TransientFirstChunkBytes;
	for (std::size_t index = 0; index < chunksHeld && grown < TransientLargestChunkBytes; ++index)
		grown <<= 1;
	return std::max(grown, request);
}

static_assert(Transient_Chunk_Bytes(0, 64) == 1u << 20);
static_assert(Transient_Chunk_Bytes(3, 64) == 8u << 20);
static_assert(Transient_Chunk_Bytes(9, 64) == 8u << 20);
static_assert(Transient_Chunk_Bytes(1, 5u << 20) == 5u << 20);
}
