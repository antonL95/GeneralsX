#pragma once

#include "Common/HordeFormation.h"
#include <algorithm>
#include <cmath>

struct HordeObstacle
{
	HordePoint center;
	float major;
	float minor = 0;
	float cosine = 1;
	float sine = 0;
};

inline bool hordeSlotClear(HordePoint point, const std::vector<HordeObstacle>& obstacles)
{
	const auto roundToTen = [](float value)
	{
		const float shifted = value / 10.0f + 0.5f;
		const int whole = static_cast<int>(shifted);
		return 10.0f * (whole - (shifted < whole));
	};
	const float x = roundToTen(point.x);
	const float y = roundToTen(point.y);
	for (const auto& part : obstacles)
	{
		const float dx = x - part.center.x;
		const float dy = y - part.center.y;
		constexpr float clearance = 20.0f;
		if (part.minor == 0)
		{
			const float radius = part.major + clearance;
			if (dx * dx + dy * dy <= radius * radius)
				return false;
		}
		else
		{
			const float u = std::max(0.0f, std::abs(dx * part.cosine + dy * part.sine) - part.major);
			const float v = std::max(0.0f, std::abs(dy * part.cosine - dx * part.sine) - part.minor);
			if (u * u + v * v <= clearance * clearance)
				return false;
		}
	}
	return true;
}

inline int initialHordeSteps(HordePoint center, HordePoint slot, const std::vector<HordeObstacle>& obstacles)
{
	if (hordeSlotClear(slot, obstacles) || !hordeSlotClear(center, obstacles))
		return 16;
	for (int step = 15; step > 0; --step)
	{
		const float scale = step / 16.0f;
		if (hordeSlotClear({center.x + (slot.x - center.x) * scale,
			center.y + (slot.y - center.y) * scale}, obstacles))
			return step;
	}
	return 0;
}
