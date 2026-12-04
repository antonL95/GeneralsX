#include "RetailShader/Translator.h"

#include <gtest/gtest.h>

#include <vector>

namespace
{

using namespace RetailShader;

constexpr uint32_t identity = 0xe4;
constexpr uint32_t endToken = 0x0000ffff;

uint32_t typeBits(uint32_t type)
{
	return 0x80000000u | ((type & 7u) << 28) | ((type & 0x18u) << 8);
}

uint32_t dst(uint32_t type, uint32_t index, uint32_t mask = 0xf)
{
	return typeBits(type) | (mask << 16) | index;
}

uint32_t src(uint32_t type, uint32_t index, uint32_t swizzle = identity, uint32_t modifier = ModNone)
{
	return typeBits(type) | (swizzle << 16) | (modifier << 24) | index;
}

uint32_t op(uint32_t opcode, uint32_t length, uint32_t control = 0)
{
	return opcode | (control << 16) | (length << 24);
}

uint32_t usage(uint32_t value, uint32_t index = 0)
{
	return 0x80000000u | value | (index << 16);
}

uint32_t sampler(uint32_t samplerType)
{
	return 0x80000000u | (samplerType << 27);
}

std::vector<uint32_t> skinnedVertexShader()
{
	return {
		0xfffe0200,
		op(OpDcl, 2), usage(UsagePosition), dst(RegInput, 0),
		op(OpDcl, 2), usage(UsageBlendIndices), dst(RegInput, 3),
		op(OpDcl, 2), usage(UsageTexcoord), dst(RegInput, 5),
		op(OpMova, 2), dst(RegAddress, 0, 1), src(RegInput, 3, 0x00),
		op(OpDp4, 4), dst(RegOutput, 0, 1), src(RegInput, 0), src(RegConst, 10) | 0x2000, src(RegAddress, 0, 0x00),
		op(OpM4x4, 3), dst(RegRasterOut, 0), src(RegInput, 0), src(RegConst, 0),
		op(OpMov, 2), dst(RegOutput, 0, 0xe), src(RegInput, 5),
		endToken,
	};
}

std::vector<uint32_t> killingPixelShader(uint32_t samplerType)
{
	return {
		0xffff0200,
		op(OpDcl, 2), usage(0), dst(RegTexture, 0),
		op(OpDcl, 2), sampler(samplerType), dst(RegSampler, 0),
		op(OpTex, 3), dst(RegTemp, 0), src(RegTexture, 0), src(RegSampler, 0),
		op(OpTexkill, 1), dst(RegTemp, 0),
		op(OpMov, 2), dst(RegColorOut, 0), src(RegTemp, 0),
		endToken,
	};
}

std::vector<uint32_t> loopingVertexShader()
{
	return {
		0xfffe0300,
		op(OpDcl, 2), usage(UsagePosition), dst(RegInput, 0),
		op(OpDcl, 2), usage(UsagePosition), dst(RegOutput, 0),
		op(OpDcl, 2), usage(UsageTexcoord, 1), dst(RegOutput, 1),
		op(OpMov, 2), dst(RegOutput, 0), src(RegInput, 0),
		op(OpMov, 2), dst(RegOutput, 1), src(RegConst, 0),
		op(OpLoop, 2), src(RegLoop, 0), src(RegConstInt, 0),
		op(OpAdd, 4), dst(RegOutput, 1), src(RegOutput, 1), src(RegConst, 4) | 0x2000, src(RegLoop, 0, 0x00),
		op(OpEndLoop, 0),
		endToken,
	};
}

Translation translated(const std::vector<uint32_t> &tokens, Language language)
{
	Options options;
	options.language = language;
	std::string error;
	const auto result = translate(tokens, options, error);
	EXPECT_TRUE(result.has_value()) << error;
	return result.value_or(Translation{});
}

}

TEST(RetailShaderTest, DecodesModelAndInstructions)
{
	std::string error;
	const auto shader = decode(skinnedVertexShader(), error);
	ASSERT_TRUE(shader.has_value()) << error;
	EXPECT_FALSE(shader->pixel);
	EXPECT_EQ(shader->major, 2u);
	EXPECT_EQ(shader->minor, 0u);
	ASSERT_EQ(shader->code.size(), 7u);
	EXPECT_EQ(shader->code[4].opcode, static_cast<uint32_t>(OpDp4));
	EXPECT_TRUE(shader->code[4].sources[1].relative);
	EXPECT_EQ(shader->code[4].sources[1].relativeType, static_cast<uint32_t>(RegAddress));
}

TEST(RetailShaderTest, RejectsTruncatedAndForeignTokens)
{
	std::string error;
	auto tokens = skinnedVertexShader();
	tokens.resize(tokens.size() - 3);
	EXPECT_FALSE(decode(tokens, error).has_value());
	EXPECT_FALSE(error.empty());
	const std::vector<uint32_t> foreign{0x12345678, endToken};
	EXPECT_FALSE(decode(foreign, error).has_value());
}

TEST(RetailShaderTest, VertexInputsKeepTheirRegisterAsLocation)
{
	const auto result = translated(skinnedVertexShader(), Language::Glsl);
	ASSERT_EQ(result.interface.inputs.size(), 3u);
	EXPECT_EQ(result.interface.inputs[1].location, 3u);
	EXPECT_EQ(result.interface.inputs[1].usage, static_cast<uint32_t>(UsageBlendIndices));
	EXPECT_EQ(result.interface.inputs[2].location, 5u);
	EXPECT_TRUE(result.interface.relativeConstants);
	EXPECT_NE(result.text.find("layout(location = 3) in vec4 in_v3;"), std::string::npos);
	EXPECT_NE(result.text.find("invariant gl_Position;"), std::string::npos);
}

TEST(RetailShaderTest, VertexShadersWriteEveryLegacyVarying)
{
	const auto result = translated(skinnedVertexShader(), Language::Msl);
	EXPECT_EQ(result.interface.varyings.size(), 11u);
	EXPECT_NE(result.text.find("[[user(locn10)]]"), std::string::npos);
	EXPECT_NE(result.text.find("[[position, invariant]]"), std::string::npos);
	EXPECT_EQ(result.entry, "retail_main");
}

TEST(RetailShaderTest, PixelShaderRecordsTexturesAndDiscard)
{
	for (const auto language : {Language::Msl, Language::Glsl})
	{
		const auto result = translated(killingPixelShader(2), language);
		ASSERT_EQ(result.interface.textures.size(), 1u);
		EXPECT_EQ(result.interface.textures[0].slot, 0u);
		EXPECT_EQ(result.interface.textures[0].kind, TextureKind::Texture2D);
		EXPECT_TRUE(result.interface.discards);
		EXPECT_TRUE(result.interface.pixel);
	}
}

TEST(RetailShaderTest, CubeAndVolumeSamplersPickTheirTextureType)
{
	EXPECT_NE(translated(killingPixelShader(3), Language::Msl).text.find("texturecube<float>"), std::string::npos);
	EXPECT_NE(translated(killingPixelShader(4), Language::Glsl).text.find("sampler3D"), std::string::npos);
}

TEST(RetailShaderTest, SamplingAnUndeclaredSamplerFails)
{
	auto tokens = killingPixelShader(2);
	tokens.erase(tokens.begin() + 4, tokens.begin() + 7);
	Options options;
	std::string error;
	EXPECT_FALSE(translate(tokens, options, error).has_value());
	EXPECT_FALSE(error.empty());
}

TEST(RetailShaderTest, LoopCounterAddressesConstants)
{
	const auto result = translated(loopingVertexShader(), Language::Glsl);
	EXPECT_TRUE(result.interface.relativeConstants);
	EXPECT_EQ(result.interface.intConstantsUsed, 1u);
	EXPECT_NE(result.text.find("crel("), std::string::npos);
	ASSERT_FALSE(result.interface.varyings.empty());
	bool texcoordOne = false;
	for (const auto &varying : result.interface.varyings)
		texcoordOne = texcoordOne || (varying.location == varyingTexcoord + 1 && varying.usage == UsageTexcoord);
	EXPECT_TRUE(texcoordOne);
}

TEST(RetailShaderTest, VaryingLocationsFollowTheContract)
{
	EXPECT_EQ(varyingLocation(UsageTexcoord, 7), varyingTexcoord + 7);
	EXPECT_EQ(varyingLocation(UsageColor, 1), varyingColor + 1);
	EXPECT_EQ(varyingLocation(UsageFog, 0), varyingFog);
	EXPECT_GE(varyingLocation(UsageNormal, 0), varyingOther);
	EXPECT_LT(varyingLocation(UsagePointSize, 0), varyingLocationCount);
}

TEST(RetailShaderTest, ConstantsMatchTheStd140Block)
{
	EXPECT_EQ(sizeof(Constants), 4736u);
	EXPECT_EQ(offsetof(Constants, i), 4096u);
	EXPECT_EQ(offsetof(Constants, b), 4352u);
	EXPECT_EQ(offsetof(Constants, fixed), 4416u);
}

TEST(RetailShaderTest, BytecodeHashSeparatesPrograms)
{
	const auto first = skinnedVertexShader();
	auto second = first;
	second[1] ^= 1u;
	EXPECT_EQ(bytecodeHash(first), bytecodeHash(skinnedVertexShader()));
	EXPECT_NE(bytecodeHash(first), bytecodeHash(second));
}
