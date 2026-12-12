#pragma once

#include "GameClient/ParticleWind.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace ParticleMotion
{

constexpr std::uint32_t noSlot = 0xffffffffu;

enum class Refusal : std::uint8_t
{
	None,
	Backend,
	Attachment,
	PositionReader,
	DrawType,
	FieldAdmission,
	Count
};

struct Eligibility
{
	bool backend;
	bool attachment;
	bool positionReader;
	bool ordinarySprite;
	bool fieldAdmission;
};

constexpr Refusal classify(const Eligibility &input)
{
	if (!input.backend)
		return Refusal::Backend;
	if (input.attachment)
		return Refusal::Attachment;
	if (input.positionReader)
		return Refusal::PositionReader;
	if (!input.ordinarySprite)
		return Refusal::DrawType;
	if (input.fieldAdmission)
		return Refusal::FieldAdmission;
	return Refusal::None;
}

struct alignas(16) State
{
	std::array<float, 4> positionSize{};
	std::array<float, 4> velocityRate{};
	std::array<float, 4> factors{};
	std::array<std::uint32_t, 4> identity{};
};

struct alignas(16) Step
{
	std::array<float, 4> driftScale{};
	std::array<float, 4> originGravity{};
	std::array<float, 4> directionStrengthDistance{};
	std::array<float, 4> limits{};
	std::array<std::uint32_t, 4> flags{};

	static Step tick(std::uint32_t frame, float gravity)
	{
		Step step;
		step.originGravity[3] = gravity;
		step.flags = {1, 0, frame, 0};
		return step;
	}

	static Step draw(float scale, float x, float y, float z, const ParticleWindPass *wind,
		float amplitude, float frequency)
	{
		Step step;
		step.driftScale = {x, y, z, scale};
		if (wind)
		{
			step.originGravity = {wind->originX, wind->originY, wind->originZ, 0.0f};
			step.directionStrengthDistance = {wind->cosAngle, wind->sinAngle, wind->strength, wind->fullForceDistance};
			step.limits = {wind->noForceDistance, amplitude, frequency, 0.0f};
			step.flags[1] = 1;
		}
		return step;
	}
};

struct alignas(16) Invocation
{
	std::array<std::uint32_t, 4> range{};
	State seed;
};

struct Estimate
{
	std::array<float, 3> position;
	float margin;
};

inline Estimate estimate(const State &seed, const Step &draw, float gravity, float frames, float size)
{
	const double drag = seed.factors[0];
	double travel = frames;
	double fall = frames * (frames + 1.0) * 0.5;
	if (std::abs(1.0 - drag) > 1e-4)
	{
		travel = drag * (1.0 - std::pow(drag, static_cast<double>(frames))) / (1.0 - drag);
		fall = drag * (frames - travel) / (1.0 - drag);
	}
	Estimate result{};
	for (unsigned axis = 0; axis < 3; ++axis)
		result.position[axis] = static_cast<float>(seed.positionSize[axis] + seed.velocityRate[axis] * travel +
			static_cast<double>(draw.driftScale[axis]) * frames);
	result.position[2] += static_cast<float>(gravity * fall);
	const auto &[x, y, z, unused] = seed.velocityRate;
	const auto &drift = draw.driftScale;
	result.margin = std::sqrt(x * x + y * y + z * z) + std::sqrt(drift[0] * drift[0] + drift[1] * drift[1] + drift[2] * drift[2]) +
		std::abs(gravity) * frames;
	if (draw.flags[1] == 0)
		return result;
	const auto &direction = draw.directionStrengthDistance;
	const ParticleWindPass wind{draw.originGravity[0], draw.originGravity[1], draw.originGravity[2], direction[0], direction[1],
		direction[3], draw.limits[0], direction[2]};
	float force = 0.0f;
	if (particleWindForce(wind, result.position[0], result.position[1], result.position[2], seed.factors[2], frames, force))
	{
		result.position[0] += wind.cosAngle * force;
		result.position[1] += wind.sinAngle * force;
	}
	constexpr float turbulencePeak = 1.4142135623730951f;
	result.margin += frames * (2.0f * std::abs(wind.strength * seed.factors[2]) +
		turbulencePeak * std::abs(draw.limits[1]) * std::max(std::abs(size), std::abs(seed.positionSize[3])));
	return result;
}

static_assert(sizeof(State) == 64);
static_assert(sizeof(Step) == 80);
static_assert(sizeof(Invocation) == 80);

}
