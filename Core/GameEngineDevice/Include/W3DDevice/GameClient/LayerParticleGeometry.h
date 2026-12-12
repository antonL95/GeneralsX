#pragma once

#include "GameClient/BillboardGroundClip.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace Render
{

struct alignas(16) ParticleRecord
{
	float position[3];
	float size;
	float angle;
	std::uint32_t colour;
	float groundAlpha;
	std::uint32_t motionSlot;
};

static_assert(sizeof(ParticleRecord) == 32);
static_assert(offsetof(ParticleRecord, angle) == 16);
static_assert(offsetof(ParticleRecord, colour) == 20);
static_assert(offsetof(ParticleRecord, groundAlpha) == 24);

ParticleRecord Pack_Particle_Record(BillboardGroundClip::Vec3 position, float size, std::uint8_t angle,
	const std::array<float, 4> &colour);
std::uint32_t Ground_Particle_Colour(const ParticleRecord &record, float alphaScale);

struct ParticleHeightSource
{
	std::span<const std::uint16_t> samples;
	std::uint32_t width = 0;
	std::uint32_t height = 0;
};

struct ParticleHeightTexture
{
	std::vector<float> texels;
	std::uint32_t width = 0;
	std::uint32_t height = 0;
};

struct ParticleHeightSamples
{
	ParticleHeightTexture terrain;
	ParticleHeightTexture border;
	std::uint32_t borderSize = 0;
	float heightScale = 0.0f;
	float inverseCellSize = 0.0f;

	float Height(float x, float y) const;
};

ParticleHeightSamples Build_Particle_Height_Samples(ParticleHeightSource terrain, ParticleHeightSource border,
	std::uint32_t borderSize, float heightScale, float inverseCellSize);

constexpr std::size_t GroundFanSlotsPerBand = (BillboardGroundClip::MaxBandVertices - 2) * 3;

struct GroundFan
{
	std::array<BillboardGroundClip::ClipVertex, GroundFanSlotsPerBand> slots{};
	std::size_t count = 0;
};

std::array<GroundFan, 2> Build_Ground_Fan_Slots(std::array<BillboardGroundClip::ClipVertex, 4> corners,
	const std::array<float, 4> &groundHeights);

}
