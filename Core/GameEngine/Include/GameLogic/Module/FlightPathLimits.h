#pragma once

#include <cstdint>

namespace FlightPathLimits
{
	constexpr uint8_t loadedPointCount(uint8_t saved, uint32_t max)
	{
		return static_cast<uint32_t>(saved) <= max ? saved : 0;
	}
}
