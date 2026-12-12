#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <cstring>

#include "GameClient/ParticleWind.h"

namespace
{
std::uint32_t Bits(float value)
{
	std::uint32_t bits;
	std::memcpy(&bits, &value, sizeof(bits));
	return bits;
}

struct Reference
{
	bool applied;
	float force;
};

Reference ReferenceForce(float ox, float oy, float oz, float x, float y, float z, float full, float none, float strength,
	float randomness, float timeScale)
{
	float vx = x - ox;
	float vy = y - oy;
	float vz = z - oz;
	float distFromWind = static_cast<float>(sqrt(vx * vx + vy * vy + vz * vz));
	if (distFromWind < none)
	{
		float windForceStrength = strength * randomness * timeScale;
		if (distFromWind > full)
			windForceStrength *= (1.0f - ((distFromWind - full) / (none - full)));
		return {true, windForceStrength};
	}
	return {false, 0.0f};
}
}

TEST(ParticleWind, ForceMatchesThePerParticleFormulaBitForBit)
{
	std::uint32_t seed = 12345u;
	const auto next = [&seed] {
		seed = seed * 1664525u + 1013904223u;
		return static_cast<float>(seed >> 8) / 16777216.0f;
	};
	int applied = 0;
	for (int round = 0; round < 20000; ++round)
	{
		ParticleWindPass pass;
		pass.originX = next() * 400.0f - 200.0f;
		pass.originY = next() * 400.0f - 200.0f;
		pass.originZ = next() * 100.0f;
		pass.fullForceDistance = next() * 100.0f;
		pass.noForceDistance = pass.fullForceDistance + 1.0f + next() * 300.0f;
		pass.strength = next() * 4.0f;
		const float x = next() * 600.0f - 300.0f;
		const float y = next() * 600.0f - 300.0f;
		const float z = next() * 200.0f;
		const float randomness = next();
		const float timeScale = next();
		float force = -1.0f;
		const bool used = particleWindForce(pass, x, y, z, randomness, timeScale, force);
		const Reference expected = ReferenceForce(pass.originX, pass.originY, pass.originZ, x, y, z, pass.fullForceDistance,
			pass.noForceDistance, pass.strength, randomness, timeScale);
		ASSERT_EQ(used, expected.applied);
		if (used)
		{
			++applied;
			ASSERT_EQ(Bits(force), Bits(expected.force));
		}
	}
	EXPECT_GT(applied, 1000);
}
