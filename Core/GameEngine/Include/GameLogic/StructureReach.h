#pragma once

namespace StructureReach
{
struct Part
{
	bool box = false;
	float majorRadius = 0.0f;
	float minorRadius = 0.0f;
	float centerX = 0.0f;
	float centerY = 0.0f;
	float cosAngle = 1.0f;
	float sinAngle = 0.0f;
};

struct Nearest
{
	float distance = 0.0f;
	float x = 0.0f;
	float y = 0.0f;
};

inline float clampTo(float value, float limit)
{
	return value < -limit ? -limit : (value > limit ? limit : value);
}

template<typename Root>
Nearest nearestPoint(const Part& part, float x, float y, Root root)
{
	const float dx = x - part.centerX;
	const float dy = y - part.centerY;
	if (part.box)
	{
		const float localX = dx * part.cosAngle + dy * part.sinAngle;
		const float localY = dy * part.cosAngle - dx * part.sinAngle;
		const float edgeX = clampTo(localX, part.majorRadius);
		const float edgeY = clampTo(localY, part.minorRadius);
		const float outX = localX - edgeX;
		const float outY = localY - edgeY;
		return {root(outX * outX + outY * outY),
			part.centerX + edgeX * part.cosAngle - edgeY * part.sinAngle,
			part.centerY + edgeX * part.sinAngle + edgeY * part.cosAngle};
	}
	const float length = root(dx * dx + dy * dy);
	if (length <= part.majorRadius)
		return {0.0f, x, y};
	const float scale = part.majorRadius / length;
	return {length - part.majorRadius, part.centerX + dx * scale, part.centerY + dy * scale};
}

inline float edgeDistance(float partDistance, float attackerRadius)
{
	const float edge = partDistance - attackerRadius;
	return edge > 0.0f ? edge : 0.0f;
}
}
