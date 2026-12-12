#pragma once

#include "GameClient/ParticleWind.h"

#include <array>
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
	SortedDraw,
	Count
};

struct Eligibility
{
	bool backend;
	bool attachment;
	bool positionReader;
	bool ordinarySprite;
	bool fieldAdmission;
	bool sorted;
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
	if (input.sorted)
		return Refusal::SortedDraw;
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

static_assert(sizeof(State) == 64);
static_assert(sizeof(Step) == 80);
static_assert(sizeof(Invocation) == 80);

}
