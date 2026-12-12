#include "W3DDevice/GameClient/LayerParticleGeometry.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace
{

using namespace Render;
using BillboardGroundClip::ClipVertex;
using BillboardGroundClip::Vec3;

TEST(RenderLayerParticles, PacksTheRecordInShaderOrder)
{
	for (const std::uint8_t angle : {0, 64, 128, 255})
	{
		const ParticleRecord record = Pack_Particle_Record({2, 3, 5}, 11, angle, {1.5f, 0.5f, -0.5f, 0.25f});
		EXPECT_EQ(record.position[0], 2.0f);
		EXPECT_EQ(record.position[1], 3.0f);
		EXPECT_EQ(record.position[2], 5.0f);
		EXPECT_EQ(record.size, 11.0f);
		EXPECT_EQ(record.angle, angle);
		EXPECT_EQ(record.colour, 0x3fff7f00u);
		EXPECT_EQ(record.groundAlpha, 0.25f);
		EXPECT_EQ(record.motionSlot, 0u);
	}
	EXPECT_EQ(sizeof(ParticleRecord), 32u);
	EXPECT_EQ(offsetof(ParticleRecord, position), 0u);
	EXPECT_EQ(offsetof(ParticleRecord, size), 12u);
	EXPECT_EQ(offsetof(ParticleRecord, angle), 16u);
	EXPECT_EQ(offsetof(ParticleRecord, colour), 20u);
	EXPECT_EQ(offsetof(ParticleRecord, groundAlpha), 24u);
	EXPECT_EQ(offsetof(ParticleRecord, motionSlot), 28u);
}

TEST(RenderLayerParticles, GroundFadeAppliesBeforeAlphaQuantization)
{
	const ParticleRecord record = Pack_Particle_Record({}, 1.0f, 0, {0.5f, 0.25f, 1.0f, 1.25f});

	EXPECT_EQ(record.colour, 0xff7f3fffu);
	EXPECT_EQ(Ground_Particle_Colour(record, 0.4f), 0x7f7f3fffu);
	EXPECT_EQ(Ground_Particle_Colour(record, 0.0f), 0x007f3fffu);
	EXPECT_EQ(Ground_Particle_Colour(record, 1.0f), record.colour);

	const ParticleRecord low = Pack_Particle_Record({}, 1.0f, 0, {0, 0, 0, 0.01f});
	EXPECT_EQ(Ground_Particle_Colour(low, 0.75f), 0x01000000u);
}

TEST(RenderLayerParticles, HeightSamplesUseBothTerrainTrianglesAndTheClampedBorderMap)
{
	std::array<std::uint16_t, 25> terrain{};
	terrain[6] = 100;
	terrain[7] = 200;
	terrain[11] = 300;
	terrain[12] = 500;
	std::array<std::uint16_t, 12> border{};
	border[4] = 600;
	border[7] = 700;
	border[8] = 65535;
	const auto heights = Build_Particle_Height_Samples({terrain, 5, 5}, {border, 4, 3}, 1, 0.5f, 0.1f);

	ASSERT_EQ(heights.terrain.texels.size(), terrain.size());
	ASSERT_EQ(heights.border.texels.size(), border.size());
	EXPECT_EQ(heights.border.texels[8], 65535.0f);
	EXPECT_FLOAT_EQ(heights.Height(2.5f, 7.5f), 150.0f);
	EXPECT_FLOAT_EQ(heights.Height(7.5f, 2.5f), 125.0f);
	EXPECT_FLOAT_EQ(heights.Height(5.0f, 5.0f), 150.0f);
	EXPECT_FLOAT_EQ(heights.Height(-0.1f, 0.0f), 300.0f);
	EXPECT_FLOAT_EQ(heights.Height(900.0f, 0.0f), 350.0f);
	EXPECT_FLOAT_EQ(heights.Height(-900.0f, 900.0f), 32767.5f);
}

TEST(RenderLayerParticles, HeightSamplesReuseTheSameMapForItsBorder)
{
	const std::array<std::uint16_t, 4> terrain{5, 15, 25, 35};
	const auto heights = Build_Particle_Height_Samples({terrain, 2, 2}, {terrain, 2, 2}, 0, 2.0f, 0.1f);

	EXPECT_TRUE(heights.border.texels.empty());
	EXPECT_FLOAT_EQ(heights.Height(-0.1f, 900.0f), 50.0f);
	EXPECT_FLOAT_EQ(heights.Height(10.0f, 0.0f), 30.0f);
	EXPECT_FLOAT_EQ(Build_Particle_Height_Samples({}, {}, 0, 2.0f, 0.1f).Height(0.0f, 0.0f), 0.0f);
}

TEST(RenderLayerParticles, NegativeCellBoundaryUsesTheLegacyFloorForBorderSelection)
{
	std::array<std::uint16_t, 25> terrain{};
	terrain[11] = 100;
	std::array<std::uint16_t, 12> border{};
	border[8] = 370;
	const auto heights = Build_Particle_Height_Samples({terrain, 5, 5}, {border, 4, 3}, 2, 1.0f, 0.1f);

	EXPECT_FLOAT_EQ(heights.Height(-10.0f, 0.0f), 370.0f);
}

TEST(RenderLayerParticles, GroundFanSlotsReplayTheClippedTriangles)
{
	const std::array<std::array<float, 4>, 6> grounds{{
		{0, 0, 0, 0}, {100, 100, 100, 100}, {50, 50, 50, 50}, {10, 70, 10, 70},
		{47.75f, 47.75f, 47.75f, 47.75f}, {49.75f, 49.75f, 49.75f, 49.75f},
	}};
	for (const std::uint8_t angle : {0, 64, 128})
	{
		std::array<ClipVertex, 4> corners{};
		BillboardGroundClip::buildQuadCorners(Vec3{100, 100, 50}, Vec3{1, 0, 0}, Vec3{0, 0, 1}, 4.0f, angle, corners);
		for (const auto &ground : grounds)
		{
			SCOPED_TRACE(angle);
			SCOPED_TRACE(ground[0]);
			auto referenceCorners = corners;
			std::vector<ClipVertex> reference;
			std::vector<std::uint16_t> indices;
			BillboardGroundClip::clipGroundBillboard(referenceCorners, ground, reference, indices);
			const auto fans = Build_Ground_Fan_Slots(corners, ground);
			std::size_t written = 0;
			for (const auto &fan : fans)
			{
				ASSERT_LE(fan.count, fan.slots.size());
				ASSERT_EQ(fan.count % 3, 0u);
				for (std::size_t i = 0; i < fan.slots.size(); ++i)
				{
					const auto &actual = fan.slots[i];
					ClipVertex expected{};
					if (i < fan.count)
					{
						ASSERT_LT(written, indices.size());
						expected = reference[indices[written++]];
					}
					EXPECT_FLOAT_EQ(actual.x, expected.x);
					EXPECT_FLOAT_EQ(actual.y, expected.y);
					EXPECT_FLOAT_EQ(actual.z, expected.z);
					EXPECT_FLOAT_EQ(actual.u, expected.u);
					EXPECT_FLOAT_EQ(actual.v, expected.v);
					EXPECT_FLOAT_EQ(actual.clearance, expected.clearance);
					EXPECT_FLOAT_EQ(actual.alphaScale, expected.alphaScale);
				}
			}
			EXPECT_EQ(written, indices.size());
		}
	}
}

}
