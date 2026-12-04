#include "RetailShader/FixedDraw.h"

#include <gtest/gtest.h>

#include <bit>
#include <cmath>

namespace
{

using namespace RetailShader;

uint32_t word(float value)
{
	return std::bit_cast<uint32_t>(value);
}

void identity(float (&m)[4][4])
{
	for (unsigned row = 0; row < 4; ++row)
		for (unsigned column = 0; column < 4; ++column)
			m[row][column] = row == column ? 1.0f : 0.0f;
}

FixedDrawState terrainState()
{
	FixedDrawState state;
	uint32_t stride = 0;
	std::string error;
	state.elements = *fvfElements(0x002 | 0x010 | 0x040 | 0x100, stride, error);
	identity(state.world);
	identity(state.view);
	identity(state.projection);
	for (auto &matrix : state.texture)
		identity(matrix);
	for (uint32_t stage = 0; stage < fixedStageCount; ++stage)
	{
		state.stage[stage][1] = stage == 0 ? 4 : 1;
		state.stage[stage][2] = 2;
		state.stage[stage][3] = 0;
		state.stage[stage][4] = stage == 0 ? 4 : 1;
		state.stage[stage][5] = 2;
		state.stage[stage][6] = 0;
		state.stage[stage][11] = stage;
		state.stage[stage][26] = 1;
		state.stage[stage][27] = 1;
		state.stage[stage][28] = 1;
	}
	state.render[141] = 1;
	state.render[145] = 1;
	state.render[146] = 2;
	return state;
}

}

TEST(RetailShaderFixedDraw, FvfElementsFollowTheD3DOrder)
{
	uint32_t stride = 0;
	std::string error;
	const auto elements = fvfElements(0x004 | 0x040 | 0x080 | 0x200 | (1u << 18), stride, error);
	ASSERT_TRUE(elements) << error;
	ASSERT_EQ(elements->size(), 5u);
	EXPECT_EQ((*elements)[0].usage, 9u);
	EXPECT_EQ((*elements)[0].type, DeclType::Float4);
	EXPECT_EQ((*elements)[1].offset, 16u);
	EXPECT_EQ((*elements)[2].index, 1u);
	EXPECT_EQ((*elements)[3].type, DeclType::Float2);
	EXPECT_EQ((*elements)[4].type, DeclType::Float3);
	EXPECT_EQ((*elements)[4].offset, 32u);
	EXPECT_EQ(stride, 44u);
	EXPECT_FALSE(fvfElements(0x006, stride, error));
}

TEST(RetailShaderFixedDraw, KeysFromTheTerrainState)
{
	auto state = terrainState();
	std::string error;
	const auto vertex = fixedVertexKey(state, true, error);
	ASSERT_TRUE(vertex) << error;
	EXPECT_EQ(vertex->position, PositionKind::Object);
	EXPECT_TRUE(vertex->normal);
	EXPECT_TRUE(vertex->diffuse);
	EXPECT_FALSE(vertex->specular);
	EXPECT_EQ(vertex->texcoordSizes[0], 2);
	EXPECT_FALSE(vertex->lighting);
	EXPECT_EQ(vertex->stages[1], FixedVertexStage{});
	const auto pixel = fixedPixelKey(state, error);
	ASSERT_TRUE(pixel) << error;
	EXPECT_EQ(pixel->stages[0].colorOperation, StageOperation::Modulate);
	EXPECT_EQ(pixel->stages[0].colorArguments[1], StageArgument::Texture);
	EXPECT_EQ(pixel->stages[0].colorArguments[2], StageArgument::Diffuse);
	EXPECT_EQ(pixel->stages[1].colorOperation, StageOperation::Disable);

	state.stage[0][11] = 0x20000;
	state.stage[0][24] = 2;
	state.render[137] = 1;
	state.lights.resize(3);
	for (auto &light : state.lights)
		light.type = 3;
	const auto lit = fixedVertexKey(state, true, error);
	ASSERT_TRUE(lit) << error;
	EXPECT_EQ(lit->stages[0].source, TexcoordSource::CameraPosition);
	EXPECT_EQ(lit->stages[0].transformCount, 2);
	EXPECT_EQ(lit->lights[2], LightKind::Directional);
	EXPECT_EQ(lit->lights[3], LightKind::None);
	EXPECT_EQ(lit->diffuseSource, MaterialSource::Color1);
	EXPECT_EQ(lit->specularSource, MaterialSource::Color2);
	EXPECT_EQ(fixedVertexKey(state, false, error)->stages[1].index, 1);
	state.lights.resize(5);
	EXPECT_FALSE(fixedVertexKey(state, true, error));
}

TEST(RetailShaderFixedDraw, ClipPlaneEnableSelectsTheClipVariant)
{
	auto state = terrainState();
	std::string error;
	EXPECT_FALSE(fixedVertexKey(state, true, error)->clipPlanes);
	state.render[152] = 0x40;
	EXPECT_FALSE(fixedVertexKey(state, true, error)->clipPlanes);
	state.render[152] = 0x01;
	EXPECT_FALSE(fixedVertexKey(state, true, error)->clipPlanes);
	state.render[136] = 1;
	EXPECT_TRUE(fixedVertexKey(state, true, error)->clipPlanes);
}

TEST(RetailShaderFixedDraw, ClippingOffDisablesTheClipPlanes)
{
	auto state = terrainState();
	std::string error;
	state.render[152] = 0x3f;
	state.render[136] = 1;
	EXPECT_TRUE(fixedVertexKey(state, true, error)->clipPlanes);
	state.render[136] = 0;
	EXPECT_FALSE(fixedVertexKey(state, true, error)->clipPlanes);
}

TEST(RetailShaderFixedDraw, LeftoverTransformOnAStageTheFixedPixelSkipsKeepsTheKey)
{
	auto state = terrainState();
	std::string error;
	const auto plain = fixedKeyHash(*fixedVertexKey(state, true, error));
	state.stage[1][11] = 0;
	state.stage[1][24] = 2;
	state.stage[3][24] = 2;
	EXPECT_EQ(fixedKeyHash(*fixedVertexKey(state, true, error)), plain);
	state.stage[0][24] = 2;
	EXPECT_NE(fixedKeyHash(*fixedVertexKey(state, true, error)), plain);
}

TEST(RetailShaderFixedDraw, LeftoverTransformReachesAShaderPixel)
{
	auto state = terrainState();
	uint32_t stride = 0;
	std::string error;
	state.elements = *fvfElements(0x004 | 0x100, stride, error);
	const auto plain = fixedKeyHash(*fixedVertexKey(state, false, error));
	auto leftover = state;
	leftover.stage[0][24] = 2;
	EXPECT_NE(fixedKeyHash(*fixedVertexKey(leftover, false, error)), plain);
	leftover = state;
	leftover.stage[1][11] = 0;
	leftover.stage[1][24] = 2;
	EXPECT_NE(fixedKeyHash(*fixedVertexKey(leftover, false, error)), plain);
}

TEST(RetailShaderFixedDraw, RangeFogOnlyCountsWithVertexFog)
{
	auto state = terrainState();
	state.render[48] = 1;
	std::string error;
	EXPECT_FALSE(fixedVertexKey(state, true, error)->rangeFog);
	state.render[28] = 1;
	EXPECT_TRUE(fixedVertexKey(state, true, error)->rangeFog);
	state.render[35] = 3;
	EXPECT_FALSE(fixedVertexKey(state, true, error)->rangeFog);
}

TEST(RetailShaderFixedDraw, VertexConstantsPlaceTransformsAndLightsInEyeSpace)
{
	auto state = terrainState();
	state.world[3][0] = 5.0f;
	state.view[0][0] = 2.0f;
	state.view[3][2] = 10.0f;
	state.viewport[2] = 800.0f;
	state.viewport[3] = 600.0f;
	state.lights.resize(1);
	state.lights[0].type = 3;
	state.lights[0].direction[0] = 3.0f;
	state.lights[0].position[0] = 1.0f;
	state.lights[0].theta = 1.0f;
	Constants constants{};
	fixedVertexConstants(state, constants);
	EXPECT_FLOAT_EQ(constants.c[FixedRegister::worldView][3], 10.0f);
	EXPECT_FLOAT_EQ(constants.c[FixedRegister::worldView][0], 2.0f);
	EXPECT_FLOAT_EQ(constants.c[FixedRegister::worldView + 2][3], 10.0f);
	EXPECT_FLOAT_EQ(constants.c[FixedRegister::normalMatrix][0], 0.5f);
	EXPECT_FLOAT_EQ(constants.c[FixedRegister::viewport][2], 2.0f / 800.0f);
	const uint32_t light = FixedRegister::light;
	EXPECT_FLOAT_EQ(constants.c[light + FixedLight::direction][0], 1.0f);
	EXPECT_FLOAT_EQ(constants.c[light + FixedLight::position][0], 2.0f);
	EXPECT_FLOAT_EQ(constants.c[light + FixedLight::position][2], 10.0f);
	EXPECT_FLOAT_EQ(constants.c[light + FixedLight::spot][1], std::cos(0.5f));
	EXPECT_FLOAT_EQ(constants.c[FixedRegister::pointScale][3], 600.0f);
}

TEST(RetailShaderFixedDraw, FogModesSplitBetweenTheHalves)
{
	auto state = terrainState();
	state.render[28] = 1;
	state.render[140] = 3;
	state.render[36] = word(10.0f);
	state.render[37] = word(100.0f);
	state.render[34] = 0xff804020;
	Constants vertex{}, pixel{};
	fixedVertexConstants(state, vertex);
	fixedPixelConstants(state, pixel);
	EXPECT_EQ(vertex.fixed.fog[0], 4.0f);
	EXPECT_EQ(pixel.fixed.fog[0], 1.0f);
	EXPECT_EQ(pixel.fixed.fog[1], 10.0f);
	EXPECT_EQ(pixel.fixed.fog[2], 100.0f);
	EXPECT_FLOAT_EQ(pixel.fixed.fogColor[0], 128.0f / 255.0f);
	state.render[35] = 1;
	fixedVertexConstants(state, vertex);
	fixedPixelConstants(state, pixel);
	EXPECT_EQ(vertex.fixed.fog[0], 0.0f);
	EXPECT_EQ(pixel.fixed.fog[0], 2.0f);
	state.render[28] = 0;
	fixedPixelConstants(state, pixel);
	EXPECT_EQ(pixel.fixed.fog[0], 0.0f);
}

TEST(RetailShaderFixedDraw, PixelConstantsCarryFactorAlphaTestAndBump)
{
	auto state = terrainState();
	state.render[60] = 0x80ff0000;
	state.render[15] = 1;
	state.render[25] = 5;
	state.render[24] = 96;
	state.stage[1][7] = word(0.25f);
	state.stage[1][10] = word(-0.5f);
	state.stage[1][22] = word(2.0f);
	Constants constants{};
	fixedPixelConstants(state, constants);
	EXPECT_FLOAT_EQ(constants.c[FixedRegister::textureFactor][0], 1.0f);
	EXPECT_FLOAT_EQ(constants.c[FixedRegister::textureFactor][3], 128.0f / 255.0f);
	EXPECT_EQ(constants.fixed.alphaTest[0], 1.0f);
	EXPECT_EQ(constants.fixed.alphaTest[1], 96.0f);
	EXPECT_EQ(constants.fixed.alphaTest[2], 5.0f);
	EXPECT_EQ(constants.fixed.bumpMatrix[1][0], 0.25f);
	EXPECT_EQ(constants.fixed.bumpMatrix[1][3], -0.5f);
	EXPECT_EQ(constants.fixed.bumpLuminance[1][0], 2.0f);
}
