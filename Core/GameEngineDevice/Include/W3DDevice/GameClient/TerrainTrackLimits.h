#pragma once

namespace TerrainTrackLimits
{
	inline constexpr int MAX_VERTICES = 65535;

	constexpr int clampedModules(int modules, int edges)
	{
		if (modules <= 0 || edges <= 0)
			return 0;
		const int maxModules = MAX_VERTICES / (edges * 2);
		return modules < maxModules ? modules : maxModules;
	}
}
