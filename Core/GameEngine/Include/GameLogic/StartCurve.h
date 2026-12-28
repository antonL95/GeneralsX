#pragma once

#include <vector>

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

enum class Stop { None, Building, Other };

struct Departure
{
	bool stepsAside = false;
	bool onGround = false;
	bool twoLegs = false;
	Stop wideStop = Stop::None;

	constexpr bool triesTightCurve() const
	{
		return stepsAside && onGround && twoLegs && wideStop == Stop::Building;
	}
};

struct Spot
{
	float x = 0.0f;
	float y = 0.0f;
};

inline float tightRadius(float length)
{
	constexpr float TIGHT_RADIUS = 5.0f;
	return length * 0.5f < TIGHT_RADIUS ? length * 0.5f : TIGHT_RADIUS;
}

template<class Math>
int pointCount(float radius, float angle)
{
	const float turned = angle < 0.0f ? -angle : angle;
	const int count = static_cast<int>(Math::ceil(radius * (1.0f / 30.0f) * turned * 5.092958f));
	return count > 128 ? 128 : count;
}

template<class Math>
std::vector<Spot> tightCurve(Spot start, Spot heading, float direction, Spot corner)
{
	const float wayX = corner.x - start.x;
	const float wayY = corner.y - start.y;
	const float radius = tightRadius(Math::sqrt(wayX * wayX + wayY * wayY));
	const Spot centre{start.x - direction * heading.y * radius, start.y + direction * heading.x * radius};
	const Spot goal{corner.x - centre.x, corner.y - centre.y};
	if (goal.x * goal.x + goal.y * goal.y <= radius * radius)
		return {};
	const float angle = sweep<Math>(radius, direction, heading.x, heading.y, goal.x, goal.y, true);
	const int count = pointCount<Math>(radius, angle);
	if (count < 2)
		return {};
	const Spot out{direction * heading.y, -direction * heading.x};
	std::vector<Spot> points;
	for (int i = 1; i <= count; ++i)
	{
		const float step = angle * static_cast<float>(i) / static_cast<float>(count);
		const float cosine = Math::cos(step);
		const float sine = Math::sin(step);
		points.push_back({centre.x + radius * (out.x * cosine - out.y * sine), centre.y + radius * (out.x * sine + out.y * cosine)});
	}
	return points;
}
}
