#pragma once

namespace StartCurve
{
template<class Math>
float sweep(float radius, float direction, float headingX, float headingY, float goalX, float goalY, bool toCornerHeading)
{
	const float distance = Math::sqrt(goalX * goalX + goalY * goalY);
	const float rx = direction * headingY;
	const float ry = -direction * headingX;
	const auto exitAngle = [&](float ratio) {
		const float tangent = Math::sqrt(1.0f - ratio * ratio);
		const float tx = goalX / distance * ratio + direction * goalY / distance * tangent;
		const float ty = goalY / distance * ratio - direction * goalX / distance * tangent;
		return Math::atan2(rx * ty - ry * tx, rx * tx + ry * ty);
	};
	float angle = exitAngle(toCornerHeading ? 0.0f : radius / distance);
	if (toCornerHeading && angle * direction < 0.0f && goalX * headingX + goalY * headingY > 0.0f)
		angle = exitAngle(radius / distance);
	if (angle * direction < 0.0f)
		angle += direction * 2.0f * 3.14159265358979323846f;
	return angle;
}

inline float halfway(float from, float to)
{
	return (from + to) * 0.5f;
}
}
