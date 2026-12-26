#pragma once

#include <optional>

struct PorterHomeRules
{
	static constexpr float keepDistance = 250.0f;
	static constexpr float enemyDistance = 450.0f;
	static constexpr float restDistance = 200.0f;

	struct Point
	{
		float x;
		float y;
	};

	static std::optional<Point> goal(const Point& porter, const Point& keep, float distance, bool human, bool enemyNear)
	{
		if (human || !enemyNear || distance <= keepDistance)
			return std::nullopt;
		const float scale = restDistance / distance;
		return Point{keep.x + (porter.x - keep.x) * scale, keep.y + (porter.y - keep.y) * scale};
	}
};
