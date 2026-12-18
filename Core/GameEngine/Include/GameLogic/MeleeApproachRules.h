#pragma once

namespace MeleeApproachRules
{
struct Staging
{
	float distance;
	float threshold;

	bool required(float distanceSquared) const
	{
		return threshold > 0.0f && distanceSquared >= threshold * threshold;
	}
};

inline Staging staging(float approach, float tolerance, float radius)
{
	if (approach <= 0.0f)
		return {};
	const float distance = radius + approach;
	return {distance, distance + (tolerance > 0.0f ? tolerance : 0.0f)};
}

inline bool facesApproach(float forwardDistance)
{
	return forwardDistance > 0.0f;
}

inline bool needsContactTurn(float relativeAngle, float aimDelta)
{
	const float tolerance = aimDelta > 0.035f ? aimDelta : 0.035f;
	return relativeAngle <= -tolerance || relativeAngle >= tolerance;
}

inline bool canStepAlongAxis(float facingError, float reversalError, float aimDelta)
{
	return !needsContactTurn(facingError, aimDelta) || !needsContactTurn(reversalError, aimDelta);
}

inline bool isDirectApproach(float facingError, float travelError, float aimDelta)
{
	return !needsContactTurn(facingError, aimDelta) && !needsContactTurn(travelError, aimDelta);
}

inline bool shouldHandOver(float distanceSquared, float threshold)
{
	return threshold > 0.0f && distanceSquared < threshold * threshold;
}
}
