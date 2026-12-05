#include "RetailShader/HandWritten.h"

#ifdef RETAIL_SHADER_HAS_SPIRV
#include "RetailShader/Spirv.h"
#endif

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace
{

using namespace RetailShader;

constexpr uint32_t terrainShadowDepthTokens[] = {
	0xffff0104,
	0x00000040, 0x80070000, 0xb0e40000,
	0x00000005, 0x83010001, 0x80000000, 0xa0000000,
	0x00000005, 0x83010001, 0x80000001, 0xa0000000,
	0x00000005, 0x82010001, 0x80000001, 0xa0550000,
	0x00000013, 0x80020000, 0x80000001,
	0x00000004, 0x80010000, 0x80550000, 0xa0aa0000, 0x80000000,
	0x00000001, 0x80080000, 0xa0000000,
	0x0000ffff
};

constexpr uint32_t terrainShadowCutoutDepthTokens[] = {
	0xffff0104,
	0x00000040, 0x80070000, 0xb0e40000,
	0x00000042, 0x800f0001, 0xb0e40001,
	0x00000005, 0x83010002, 0x80000000, 0xa0000000,
	0x00000005, 0x83010002, 0x80000002, 0xa0000000,
	0x00000005, 0x82010002, 0x80000002, 0xa0550000,
	0x00000013, 0x80020000, 0x80000002,
	0x00000004, 0x80010000, 0x80550000, 0xa0aa0000, 0x80000000,
	0x00000001, 0x80080000, 0x80ff0001,
	0x0000ffff
};

constexpr uint32_t terrainShadowReceiveTokens[] = {
	0xffff0104,
	0x00000040, 0x80070004, 0xb0e40000,
	0x00000042, 0x800f0000, 0xb0e40000,
	0x00000042, 0x800f0001, 0xb0e40001,
	0x00000042, 0x800f0002, 0xb0e40002,
	0x00000042, 0x800f0003, 0xb0e40003,
	0x00000005, 0x80030005, 0x80e40004, 0xa0000002,
	0x00000013, 0x80030005, 0x80e40005,
	0x00000003, 0x80040004, 0x80aa0004, 0xa0550000,
	0x00000004, 0x80010000, 0x80550000, 0xa0000000, 0x80000000,
	0x00000004, 0x80010001, 0x80550001, 0xa0000000, 0x80000001,
	0x00000004, 0x80010002, 0x80550002, 0xa0000000, 0x80000002,
	0x00000004, 0x80010003, 0x80550003, 0xa0000000, 0x80000003,
	0x00000003, 0x80010000, 0x80aa0004, 0x80000000,
	0x00000003, 0x80010001, 0x80aa0004, 0x80000001,
	0x00000003, 0x80010002, 0x80aa0004, 0x80000002,
	0x00000003, 0x80010003, 0x80aa0004, 0x80000003,
	0x0000fffd,
	0x00000058, 0x80010000, 0x80000000, 0xa0aa0000, 0xa0ff0000,
	0x00000058, 0x80010001, 0x80000001, 0xa0aa0000, 0xa0ff0000,
	0x00000058, 0x80010002, 0x80000002, 0xa0aa0000, 0xa0ff0000,
	0x00000058, 0x80010003, 0x80000003, 0xa0aa0000, 0xa0ff0000,
	0x00000012, 0x80010000, 0x80000005, 0x80000001, 0x80000000,
	0x00000012, 0x80010002, 0x80000005, 0x80000003, 0x80000002,
	0x00000012, 0x80010000, 0x80550005, 0x80000002, 0x80000000,
	0x00000004, 0x80070000, 0x80000000, 0xa0e40001, 0xa0ff0001,
	0x0000ffff
};

constexpr uint32_t bloomExtractTokens[] = {
	0xffff0101,
	0x00000051, 0xa00f0000, 0x3e991687, 0x3f1645a2, 0x3de978d5, 0x00000000,
	0x00000051, 0xa00f0001, 0x3f333333, 0x3f333333, 0x3f333333, 0x00000000,
	0x00000051, 0xa00f0002, 0x40000000, 0x40000000, 0x40000000, 0x3f800000,
	0x00000042, 0xb00f0000,
	0x00000008, 0x80070001, 0xb0e40000, 0xa0e40000,
	0x00000003, 0x80170001, 0x80e40001, 0xa0e40001,
	0x00000005, 0x80070000, 0xb0e40000, 0x80e40001,
	0x00000005, 0x80070000, 0x80e40000, 0xa0e40002,
	0x40000001, 0x80080000, 0xa0e40002,
	0x0000ffff
};

constexpr uint32_t bloomBlur4TapTokens[] = {
	0xffff0101,
	0x00000051, 0xa00f0000, 0x3e800000, 0x3e800000, 0x3e800000, 0x3e800000,
	0x00000042, 0xb00f0000,
	0x00000042, 0xb00f0001,
	0x00000042, 0xb00f0002,
	0x00000042, 0xb00f0003,
	0x00000002, 0x800f0000, 0xb0e40000, 0xb0e40001,
	0x00000002, 0x800f0001, 0xb0e40002, 0xb0e40003,
	0x00000002, 0x800f0000, 0x80e40000, 0x80e40001,
	0x00000005, 0x800f0000, 0x80e40000, 0xa0e40000,
	0x0000ffff
};

constexpr uint32_t bloomCompositeHdrTokens[] = {
	0xffff0101,
	0x00000051, 0xa00f0000, 0x3f266666, 0x3f266666, 0x3f266666, 0x3f800000,
	0x00000051, 0xa00f0001, 0x3e4ccccd, 0x3e4ccccd, 0x3e4ccccd, 0x00000000,
	0x00000042, 0xb00f0000,
	0x00000042, 0xb00f0001,
	0x00000004, 0x80070000, 0xb0e40001, 0xa0e40000, 0xb0e40000,
	0x00000005, 0x80070001, 0x80e40000, 0xa0e40001,
	0x00000001, 0x80070001, 0x86e40001,
	0x00000005, 0x80070000, 0x80e40000, 0x80e40001,
	0x40000001, 0x80080000, 0xb0e40000,
	0x0000ffff
};

constexpr uint32_t postCopyTokens[] = {
	0xffff0101,
	0x00000042, 0xb00f0000,
	0x00000001, 0x800f0000, 0xb0e40000,
	0x0000ffff
};

constexpr uint32_t bloomCompositeTokens[] = {
	0xffff0101,
	0x00000051, 0xa00f0000, 0x3f266666, 0x3f266666, 0x3f266666, 0x3f800000,
	0x00000042, 0xb00f0000,
	0x00000042, 0xb00f0001,
	0x00000004, 0x80170000, 0xb0e40001, 0xa0e40000, 0xb0e40000,
	0x40000001, 0x80080000, 0xb0e40000,
	0x0000ffff
};

constexpr uint32_t toneMapOnlyTokens[] = {
	0xffff0101,
	0x00000051, 0xa00f0001, 0x3e4ccccd, 0x3e4ccccd, 0x3e4ccccd, 0x00000000,
	0x00000042, 0xb00f0000,
	0x00000005, 0x80070001, 0xb0e40000, 0xa0e40001,
	0x00000001, 0x80070001, 0x86e40001,
	0x00000005, 0x80070000, 0xb0e40000, 0x80e40001,
	0x40000001, 0x80080000, 0xb0e40000,
	0x0000ffff
};

constexpr uint32_t postFxaaTokens[] = {
	0xffff0101,
	0x00000051, 0xa00f0000, 0x3e991687, 0x3f1645a2, 0x3de978d5, 0x00000000,
	0x00000051, 0xa00f0001, 0x3eaaaaaf, 0x3eaaaaaf, 0x3eaaaaaf, 0x3f800000,
	0x00000042, 0xb00f0000,
	0x00000042, 0xb00f0001,
	0x00000042, 0xb00f0002,
	0x00000042, 0xb00f0003,
	0x00000002, 0x800f0000, 0xb0e40001, 0xb0e40002,
	0x00000002, 0x800f0000, 0x80e40000, 0xb0e40003,
	0x00000005, 0x800f0000, 0x80e40000, 0xa0e40001,
	0x00000003, 0x800f0001, 0xb0e40001, 0xb0e40003,
	0x00000008, 0x80070001, 0x80e40001, 0xa0e40000,
	0x00000012, 0x80070000, 0x80e40001, 0x80e40000, 0xb0e40000,
	0x40000001, 0x80080000, 0xb0e40000,
	0x0000ffff
};

constexpr uint32_t glowBlur4TapTokens[] = {
	0xffff0101,
	0x00000042, 0xb00f0000,
	0x00000042, 0xb00f0001,
	0x00000042, 0xb00f0002,
	0x00000042, 0xb00f0003,
	0x00000005, 0x800f0000, 0xb0e40000, 0xa0e40000,
	0x00000004, 0x800f0000, 0xb0e40001, 0xa0e40001, 0x80e40000,
	0x00000004, 0x800f0000, 0xb0e40002, 0xa0e40002, 0x80e40000,
	0x00000004, 0x800f0000, 0xb0e40003, 0xa0e40003, 0x80e40000,
	0x0000ffff
};

constexpr uint32_t colorLookupAtlasTokens[] = {
	0xffff0104,
	0x00000042, 0x800f0000, 0xb0e40000,
	0x00000004, 0x83040001, 0x80aa0000, 0xa0000000, 0xa0550000,
	0x00000005, 0x82040001, 0x80aa0001, 0xa0000000,
	0x00000013, 0x80040003, 0x80aa0001,
	0x00000003, 0x80040001, 0x80aa0001, 0x80aa0003,
	0x00000004, 0x80010001, 0x80000000, 0xa0000001, 0xa0550001,
	0x00000004, 0x80010001, 0x80aa0001, 0xa0000002, 0x80000001,
	0x00000001, 0x80060001, 0x80550000,
	0x00000002, 0x80070002, 0x80e40001, 0xa0e40002,
	0x0000fffd,
	0x00000042, 0x800f0001, 0x80e40001,
	0x00000042, 0x800f0002, 0x80e40002,
	0x00000012, 0x80070001, 0x80aa0003, 0x80e40002, 0x80e40001,
	0x00000012, 0x80070000, 0xa0ff0002, 0x80e40001, 0x80e40000,
	0x00000001, 0x80080000, 0xa0ff0000,
	0x0000ffff
};

constexpr uint32_t waterReflectionTokens[] = {
	0xffff0101,
	0x00000051, 0xa00f0001, 0x3eaaaaab, 0x3eaaaaab, 0x3eaaaaab, 0x00000000,
	0x00000042, 0xb00f0000,
	0x00000008, 0x80070001, 0xb0e40000, 0xa0e40001,
	0x00000001, 0x80070001, 0x86e40001,
	0x00000002, 0x80070001, 0x80e40001, 0x80e40001,
	0x00000002, 0x80070001, 0x80e40001, 0x80e40001,
	0x00000005, 0x80070000, 0x80e40001, 0xa0e40000,
	0x00000001, 0x80070000, 0x86e40000,
	0x40000001, 0x80080000, 0xa0e40000,
	0x0000ffff
};

struct ExpectedPixelShader
{
	const char *name;
	std::span<const uint32_t> tokens;
	uint32_t minor;
	uint32_t floatConstants;
	std::vector<uint32_t> texcoords;
	std::vector<uint32_t> textureSlots;
};

void checkPixelShader(const ExpectedPixelShader &expected)
{
	std::string error;
	const auto direct = handWrittenShader(expected.tokens, error);
	ASSERT_TRUE(direct.has_value()) << expected.name << ": " << error;
	EXPECT_TRUE(error.empty()) << expected.name;

	const auto routed = translate(expected.tokens, Options{}, error);
	ASSERT_TRUE(routed.has_value()) << expected.name << ": " << error;
	EXPECT_EQ(routed->text, direct->text) << expected.name;
	EXPECT_EQ(direct->entry, "main") << expected.name;
	EXPECT_TRUE(direct->shaderInterface.pixel) << expected.name;
	EXPECT_EQ(direct->shaderInterface.major, 1u) << expected.name;
	EXPECT_EQ(direct->shaderInterface.minor, expected.minor) << expected.name;
	EXPECT_TRUE(direct->shaderInterface.inputs.empty()) << expected.name;
	EXPECT_EQ(direct->shaderInterface.floatConstantsUsed, expected.floatConstants) << expected.name;
	EXPECT_EQ(direct->shaderInterface.intConstantsUsed, 0u) << expected.name;
	EXPECT_EQ(direct->shaderInterface.boolConstantsUsed, 0u) << expected.name;
	EXPECT_FALSE(direct->shaderInterface.relativeConstants) << expected.name;
	EXPECT_FALSE(direct->shaderInterface.writesDepth) << expected.name;
	EXPECT_FALSE(direct->shaderInterface.usesBumpMatrices) << expected.name;

	ASSERT_EQ(direct->shaderInterface.textures.size(), expected.textureSlots.size()) << expected.name;
	for (size_t i = 0; i < expected.textureSlots.size(); ++i)
	{
		EXPECT_EQ(direct->shaderInterface.textures[i].slot, expected.textureSlots[i]) << expected.name;
		EXPECT_EQ(direct->shaderInterface.textures[i].kind, TextureKind::Texture2D) << expected.name;
		EXPECT_FALSE(direct->shaderInterface.textures[i].vertexStage) << expected.name;
	}

	ASSERT_EQ(direct->shaderInterface.varyings.size(), expected.texcoords.size() + 1) << expected.name;
	for (size_t i = 0; i < expected.texcoords.size(); ++i)
	{
		EXPECT_EQ(direct->shaderInterface.varyings[i].location, varyingTexcoord + expected.texcoords[i]) << expected.name;
		EXPECT_EQ(direct->shaderInterface.varyings[i].usage, static_cast<uint32_t>(UsageTexcoord)) << expected.name;
		EXPECT_EQ(direct->shaderInterface.varyings[i].usageIndex, expected.texcoords[i]) << expected.name;
	}
	EXPECT_EQ(direct->shaderInterface.varyings.back().location, varyingFog) << expected.name;
	EXPECT_EQ(direct->shaderInterface.varyings.back().usage, static_cast<uint32_t>(UsageFog)) << expected.name;

	const auto layout = uniformLayout(direct->shaderInterface);
	EXPECT_EQ(layout.floatRegisters, expected.floatConstants) << expected.name;
	EXPECT_EQ(layout.bytes(), expected.floatConstants * uniformRegisterBytes + uniformBoolBytes + uniformFixedBytes)
		<< expected.name;

	EXPECT_NE(direct->text.find("layout(location = 0) out vec4 out_c0;"), std::string::npos) << expected.name;
	EXPECT_NE(direct->text.find("d_alpha_pass"), std::string::npos) << expected.name;
	EXPECT_NE(direct->text.find("d_fog_factor"), std::string::npos) << expected.name;

#ifdef RETAIL_SHADER_HAS_SPIRV
	const auto spirv = translateToSpirv(expected.tokens, Options{}, error);
	ASSERT_TRUE(spirv.has_value()) << expected.name << ": " << error;
	ASSERT_FALSE(spirv->spirv.empty()) << expected.name;
	EXPECT_EQ(spirv->spirv[0], 0x07230203u) << expected.name;

	const auto msl = translateToMslThroughSpirv(expected.tokens, Options{}, error);
	ASSERT_TRUE(msl.has_value()) << expected.name << ": " << error;
	EXPECT_FALSE(msl->text.empty()) << expected.name;
	EXPECT_FALSE(msl->entry.empty()) << expected.name;
#endif
}

}

TEST(RetailShaderHandWrittenTest, UnknownAndEmptyReturnNulloptWithoutError)
{
	std::string error;
	EXPECT_FALSE(handWrittenShader({}, error).has_value());
	EXPECT_TRUE(error.empty());

	const std::vector<uint32_t> unknown{0xffff0101u, 0x0000ffffu};
	EXPECT_FALSE(handWrittenShader(unknown, error).has_value());
	EXPECT_TRUE(error.empty());
}

TEST(RetailShaderHandWrittenTest, TerrainShadowShadersMatchContract)
{
	checkPixelShader({"TerrainShadowDepth", terrainShadowDepthTokens, 4, 1, {0}, {}});
	checkPixelShader({"TerrainShadowCutoutDepth", terrainShadowCutoutDepthTokens, 4, 1, {0, 1}, {1}});
	checkPixelShader({"TerrainShadowReceive", terrainShadowReceiveTokens, 4, 3, {0, 1, 2, 3}, {0, 1, 2, 3}});
}

TEST(RetailShaderHandWrittenTest, PostProcessBloomShadersMatchContract)
{
	checkPixelShader({"BloomExtract", bloomExtractTokens, 1, 0, {0}, {0}});
	checkPixelShader({"BloomBlur4Tap", bloomBlur4TapTokens, 1, 0, {0, 1, 2, 3}, {0, 1, 2, 3}});
	checkPixelShader({"BloomCompositeHDR", bloomCompositeHdrTokens, 1, 0, {0, 1}, {0, 1}});
}

TEST(RetailShaderHandWrittenTest, PostProcessExtraPs11ShadersMatchContract)
{
	checkPixelShader({"Copy", postCopyTokens, 1, 0, {0}, {0}});
	checkPixelShader({"BloomComposite", bloomCompositeTokens, 1, 0, {0, 1}, {0, 1}});
	checkPixelShader({"ToneMapOnly", toneMapOnlyTokens, 1, 0, {0}, {0}});
	checkPixelShader({"FXAA", postFxaaTokens, 1, 0, {0, 1, 2, 3}, {0, 1, 2, 3}});
	checkPixelShader({"GlowBlur4Tap", glowBlur4TapTokens, 1, 4, {0, 1, 2, 3}, {0, 1, 2, 3}});
}

TEST(RetailShaderHandWrittenTest, ColorLookupAtlasMatchesContract)
{
	checkPixelShader({"ColorLookupAtlas", colorLookupAtlasTokens, 4, 3, {0}, {0, 1, 2}});
}

TEST(RetailShaderHandWrittenTest, WaterReflectionShaderMatchesContract)
{
	checkPixelShader({"WaterReflection", waterReflectionTokens, 1, 1, {0}, {0}});
}

TEST(RetailShaderHandWrittenTest, PostQuadVertexFeedsEveryPostPixelShader)
{
	const Translation vertex = postQuadVertex();
	EXPECT_FALSE(vertex.shaderInterface.pixel);
	EXPECT_TRUE(vertex.shaderInterface.inputs.empty());
	EXPECT_EQ(vertex.shaderInterface.floatConstantsUsed, postQuadShiftRegister + 1);
	EXPECT_NE(vertex.text.find("gl_VertexIndex"), std::string::npos);

	const std::span<const uint32_t> pixels[] = {bloomExtractTokens, bloomBlur4TapTokens, bloomCompositeHdrTokens,
		postCopyTokens, bloomCompositeTokens, toneMapOnlyTokens, postFxaaTokens, glowBlur4TapTokens, colorLookupAtlasTokens};
	for (const auto tokens : pixels)
	{
		std::string error;
		const auto pixel = handWrittenShader(tokens, error);
		ASSERT_TRUE(pixel.has_value()) << error;
		for (const auto &input : pixel->shaderInterface.varyings)
		{
			const auto fed = std::find_if(vertex.shaderInterface.varyings.begin(), vertex.shaderInterface.varyings.end(),
				[&](const auto &output) { return output.location == input.location; });
			ASSERT_NE(fed, vertex.shaderInterface.varyings.end()) << "location " << input.location;
			EXPECT_EQ(fed->usage, input.usage) << "location " << input.location;
			EXPECT_EQ(fed->usageIndex, input.usageIndex) << "location " << input.location;
		}
	}

#ifdef RETAIL_SHADER_HAS_SPIRV
	std::string error;
	const auto spirv = spirvFromGlsl(vertex.text, false, error);
	ASSERT_TRUE(spirv.has_value()) << error;
	EXPECT_EQ((*spirv)[0], 0x07230203u);
#endif
}
