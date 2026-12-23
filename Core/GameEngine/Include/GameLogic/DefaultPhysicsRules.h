#pragma once

namespace DefaultPhysicsRules
{
inline bool movesOverGround(bool hovers, bool hasLocomotor)
{
	return hasLocomotor && !hovers;
}

inline bool needsDefaultPhysics(bool hasPhysics, bool hasAI, bool hasGroundLocomotor, bool isHordeContainer)
{
	return !hasPhysics && hasAI && hasGroundLocomotor && !isHordeContainer;
}
}
