#pragma once

#include <cstdint>

namespace MeshLoadLimits
{
	inline constexpr uint32_t MAX_VERTICES = 65535;

	constexpr bool vertexCountFits(uint32_t vertices)
	{
		return vertices <= MAX_VERTICES;
	}

	constexpr bool triangleFits(uint32_t a, uint32_t b, uint32_t c, uint32_t vertices)
	{
		return vertexCountFits(vertices) && a < vertices && b < vertices && c < vertices;
	}
}
