#pragma once

#include <cstdint>

namespace DynamicBufferLimits
{
	inline constexpr uint32_t MAX_COUNT = 65535;
	inline constexpr uint32_t MAX_TRIANGLES_PER_CHUNK = MAX_COUNT / 3;

	constexpr bool fits(uint32_t count)
	{
		return count <= MAX_COUNT;
	}

	struct TriangleChunk
	{
		uint32_t first;
		uint32_t count;
	};

	constexpr uint32_t triangleChunkCount(uint32_t totalTriangles)
	{
		if (totalTriangles == 0)
			return 0;
		return (totalTriangles + MAX_TRIANGLES_PER_CHUNK - 1) / MAX_TRIANGLES_PER_CHUNK;
	}

	constexpr TriangleChunk triangleChunk(uint32_t index, uint32_t totalTriangles)
	{
		const uint32_t first = index * MAX_TRIANGLES_PER_CHUNK;
		if (first >= totalTriangles)
			return { totalTriangles, 0 };
		const uint32_t remaining = totalTriangles - first;
		const uint32_t count = remaining < MAX_TRIANGLES_PER_CHUNK ? remaining : MAX_TRIANGLES_PER_CHUNK;
		return { first, count };
	}
}
