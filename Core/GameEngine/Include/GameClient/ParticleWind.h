#pragma once

#include <cmath>

struct ParticleWindPass
{
	float originX = 0.0f;
	float originY = 0.0f;
	float originZ = 0.0f;
	float cosAngle = 0.0f;
	float sinAngle = 0.0f;
	float fullForceDistance = 0.0f;
	float noForceDistance = 0.0f;
	float strength = 0.0f;
};

inline float reduceParticleTurbulencePhase(float phase)
{
	return static_cast<float>(std::remainder(static_cast<double>(phase), 6.28318530717958647692));
}

inline bool particleWindForce(const ParticleWindPass &pass, float x, float y, float z, float randomness, float timeScale,
	float &force)
{
	const float vx = x - pass.originX;
	const float vy = y - pass.originY;
	const float vz = z - pass.originZ;
	const float distance = static_cast<float>(std::sqrt(vx * vx + vy * vy + vz * vz));
	if (!(distance < pass.noForceDistance))
		return false;
	force = pass.strength * randomness * timeScale;
	if (distance > pass.fullForceDistance)
		force *= (1.0f - ((distance - pass.fullForceDistance) / (pass.noForceDistance - pass.fullForceDistance)));
	return true;
}
