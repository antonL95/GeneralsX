#pragma once

namespace DefaultPhysicsRules
{
inline bool needsDefaultPhysics(bool hasPhysics, bool hasAI, bool hasLocomotorSet, bool isHordeContainer)
{
	return !hasPhysics && hasAI && hasLocomotorSet && !isHordeContainer;
}
}
