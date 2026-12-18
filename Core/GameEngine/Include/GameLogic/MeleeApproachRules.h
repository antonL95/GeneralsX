#pragma once

namespace MeleeApproachRules
{
inline bool facesApproach(float forwardDistance)
{
	return forwardDistance > 0.0f;
}

inline bool needsContactTurn(float relativeAngle, float aimDelta)
{
	const float tolerance = aimDelta > 0.035f ? aimDelta : 0.035f;
	return relativeAngle <= -tolerance || relativeAngle >= tolerance;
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
