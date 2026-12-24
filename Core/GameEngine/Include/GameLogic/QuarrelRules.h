#pragma once

#include <vector>

namespace QuarrelRules
{
inline constexpr float kPartnerDistance = 20.0f;
inline constexpr int kNearRadius = 50;
inline constexpr int kFarRadius = 59;
inline constexpr unsigned kFirstQuarrelFrames = 50u;
inline constexpr float kFacingTolerance = 0.087f;

inline bool hasRing(unsigned center, unsigned partner)
{
	return center != 0 && partner != 0;
}

template<typename Id, typename LivingMember>
inline bool lostParticipant(Id center, Id partner, LivingMember livingMember)
{
	return hasRing(center, partner) && (!livingMember(center) || !livingMember(partner));
}

template<typename EndQuarrel>
inline bool beginFormationChange(bool current, bool requested, bool allowed, EndQuarrel endQuarrel)
{
	if (current == requested || !allowed)
		return false;
	endQuarrel();
	return true;
}

struct Spot
{
	unsigned id;
	float x;
	float y;
};

struct Place
{
	int member;
	float x;
	float y;
};

struct Ring
{
	int center = -1;
	int partner = -1;
	std::vector<Place> places;
};

template<typename Draw, typename Sqrt>
inline Ring ring(const std::vector<Spot>& members, Draw draw, Sqrt sqrt)
{
	Ring result;
	const int count = static_cast<int>(members.size());
	if (count < 3)
		return result;

	float middleX = 0.0f;
	float middleY = 0.0f;
	for (const Spot& member : members)
	{
		middleX += member.x;
		middleY += member.y;
	}
	middleX /= static_cast<float>(count);
	middleY /= static_cast<float>(count);

	float best = 0.0f;
	for (int i = 0; i < count; ++i)
	{
		const float dx = members[i].x - middleX;
		const float dy = members[i].y - middleY;
		const float distance = dx * dx + dy * dy;
		if (result.center < 0 || distance < best || (distance == best && members[i].id < members[result.center].id))
		{
			result.center = i;
			best = distance;
		}
	}

	const int picked = draw(0, count - 2);
	result.partner = picked < result.center ? picked : picked + 1;

	const Spot& center = members[result.center];
	for (int i = 0; i < count; ++i)
	{
		if (i == result.center)
			continue;
		const float radius = i == result.partner ? kPartnerDistance : static_cast<float>(draw(kNearRadius, kFarRadius));
		const float dx = members[i].x - center.x;
		const float dy = members[i].y - center.y;
		const float length = sqrt(dx * dx + dy * dy);
		if (length > 0.0f)
			result.places.push_back({i, center.x + dx / length * radius, center.y + dy / length * radius});
		else
			result.places.push_back({i, center.x + radius, center.y});
	}
	return result;
}
}
