#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <cstring>

#include "GameClient/ParticleMotion.h"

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

TEST(ParticleWind, TurbulencePhaseReductionKeepsTheOffset)
{
	for (int index = -100000; index <= 100000; ++index)
	{
		const float phase = index * 0.99997f;
		const float reduced = reduceParticleTurbulencePhase(phase);
		ASSERT_NEAR(std::cos(phase) + std::sin(phase), std::cos(reduced) + std::sin(reduced), 1e-4f);
	}
}

TEST(ParticleWind, ReadersOnTheCpuKeepCpuMotion)
{
	using namespace ParticleMotion;
	EXPECT_EQ(classify({true, false, false, true, false}), Refusal::None);
	EXPECT_EQ(classify({true, true, false, true, false}), Refusal::Attachment);
	EXPECT_EQ(classify({true, false, true, true, false}), Refusal::PositionReader);
	EXPECT_EQ(classify({true, false, false, false, false}), Refusal::DrawType);
	EXPECT_EQ(classify({true, false, false, true, true}), Refusal::FieldAdmission);
}

TEST(ParticleWind, SortBoundsHoldTheMovedParticle)
{
	for (const float drag : {0.9f, 0.97f, 1.0f, 1.01f})
		for (const bool windy : {false, true})
		{
			ParticleMotion::State seed;
			seed.positionSize = {10.0f, -4.0f, 3.0f, 2.0f};
			seed.velocityRate = {0.5f, -0.25f, 1.2f, 0.05f};
			seed.factors = {drag, 0.98f, 1.5f, 2.0f};
			const ParticleWindPass wind{0.0f, 0.0f, 0.0f, 0.8f, 0.6f, 50.0f, 400.0f, 0.25f};
			const auto draw = ParticleMotion::Step::draw(1.0f, 0.05f, 0.03f, -0.02f, windy ? &wind : nullptr, 0.1f, 0.7f);
			constexpr float gravity = -0.027f;
			auto state = seed;
			for (int frame = 1; frame <= 90; ++frame)
			{
				auto &[x, y, z, size] = state.positionSize;
				state.velocityRate[2] += gravity;
				for (unsigned axis = 0; axis < 3; ++axis)
				{
					state.velocityRate[axis] *= drag;
					state.positionSize[axis] += state.velocityRate[axis] + draw.driftScale[axis];
				}
				float force = 0.0f;
				if (windy && particleWindForce(wind, x, y, z, seed.factors[2], 1.0f, force))
				{
					x += wind.cosAngle * force;
					y += wind.sinAngle * force;
					const float phase = seed.factors[3] + z * 0.7f;
					x += (std::cos(phase) + std::sin(phase)) * 0.1f * size;
				}
				state.velocityRate[3] *= seed.factors[1];
				size += state.velocityRate[3];
				const auto bounds = ParticleMotion::estimate(seed, draw, gravity, static_cast<float>(frame), size);
				for (unsigned axis = 0; axis < 3; ++axis)
					ASSERT_NEAR(state.positionSize[axis], bounds.position[axis], windy ? bounds.margin : 0.01f)
						<< "drag " << drag << " frame " << frame << " axis " << axis;
			}
		}
}
