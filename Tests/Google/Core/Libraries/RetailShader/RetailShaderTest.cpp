#include "RetailShader/Msl.h"
#include "RetailShader/Translator.h"

#include <gtest/gtest.h>

#include <cstring>
#include <string>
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

bool contains(const std::string &text, const std::string &part)
{
	return text.find(part) != std::string::npos;
}

Translation translated(const std::vector<uint32_t> &tokens)
{
	const Options options{.spirvWriter = SpirvWriter::Glslang};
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
	const auto result = translated(skinnedVertexShader());
	ASSERT_EQ(result.shaderInterface.inputs.size(), 3u);
	EXPECT_EQ(result.shaderInterface.inputs[1].location, 3u);
	EXPECT_EQ(result.shaderInterface.inputs[1].usage, static_cast<uint32_t>(UsageBlendIndices));
	EXPECT_EQ(result.shaderInterface.inputs[2].location, 5u);
	EXPECT_TRUE(result.shaderInterface.relativeConstants);
	EXPECT_NE(result.text.find("layout(location = 3) in vec4 in_v3;"), std::string::npos);
	EXPECT_NE(result.text.find("invariant gl_Position;"), std::string::npos);
}

TEST(RetailShaderTest, VertexShadersWriteEveryLegacyVarying)
{
	const auto result = translated(skinnedVertexShader());
	EXPECT_EQ(result.shaderInterface.varyings.size(), 11u);
	EXPECT_NE(result.text.find("layout(location = 10) out vec4 out_l10;"), std::string::npos);
	EXPECT_EQ(result.entry, "main");
}

TEST(RetailShaderTest, PixelShaderRecordsTexturesAndDiscard)
{
	const auto result = translated(killingPixelShader(2));
	ASSERT_EQ(result.shaderInterface.textures.size(), 1u);
	EXPECT_EQ(result.shaderInterface.textures[0].slot, 0u);
	EXPECT_EQ(result.shaderInterface.textures[0].kind, TextureKind::Texture2D);
	EXPECT_TRUE(result.shaderInterface.discards);
	EXPECT_TRUE(result.shaderInterface.pixel);
	EXPECT_NE(result.text.find("discard"), std::string::npos);
}

TEST(RetailShaderTest, CubeAndVolumeSamplersPickTheirTextureType)
{
	EXPECT_NE(translated(killingPixelShader(3)).text.find("samplerCube"), std::string::npos);
	EXPECT_NE(translated(killingPixelShader(4)).text.find("sampler3D"), std::string::npos);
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
	const auto result = translated(loopingVertexShader());
	EXPECT_TRUE(result.shaderInterface.relativeConstants);
	EXPECT_EQ(result.shaderInterface.intConstantsUsed, 1u);
	EXPECT_NE(result.text.find("crel("), std::string::npos);
	ASSERT_FALSE(result.shaderInterface.varyings.empty());
	bool texcoordOne = false;
	for (const auto &varying : result.shaderInterface.varyings)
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

TEST(RetailShaderTest, UniformBlockFollowsTheLayerLayout)
{
	EXPECT_EQ(uniformFixedBytes, 304u);
	const auto skinned = translated(skinnedVertexShader());
	const auto layout = uniformLayout(skinned.shaderInterface);
	EXPECT_EQ(layout.floatRegisters, floatConstantCount);
	EXPECT_EQ(layout.intOffset(), 4096u);
	EXPECT_EQ(layout.boolOffset(), 4096u + layout.intRegisters * 16u);
	EXPECT_EQ(layout.fixedOffset(), layout.boolOffset() + 16u);
	EXPECT_NE(skinned.text.find("vec4 c[256]; uint b; vec4 alphaTest;"), std::string::npos);
	EXPECT_EQ(skinned.text.find("position"), std::string::npos);

	const auto pixel = translated(killingPixelShader(2));
	EXPECT_EQ(pixel.text.find("ivec4 i["), std::string::npos);
	EXPECT_LT(uniformLayout(pixel.shaderInterface).floatRegisters, pixelFloatConstantCount);
}

TEST(RetailShaderTest, ConstantsPackIntoTheLayout)
{
	Constants constants;
	constants.c[1][2] = 3.0f;
	constants.i[0][0] = 7;
	constants.setBool(3, true);
	constants.setBool(5, true);
	constants.setBool(5, false);
	constants.setAlphaTest(true, CompareFunction::GreaterEqual, 96);
	const UniformLayout layout{2, 1, 4};
	const auto bytes = constants.pack(layout);
	ASSERT_EQ(bytes.size(), 2u * 16u + 16u + 16u + uniformFixedBytes);
	float value = 0.0f;
	std::memcpy(&value, bytes.data() + 16 + 8, 4);
	EXPECT_EQ(value, 3.0f);
	int32_t integer = 0;
	std::memcpy(&integer, bytes.data() + layout.intOffset(), 4);
	EXPECT_EQ(integer, 7);
	uint32_t mask = 0;
	std::memcpy(&mask, bytes.data() + layout.boolOffset(), 4);
	EXPECT_EQ(mask, 1u << 3);
	float alpha[4] = {};
	std::memcpy(alpha, bytes.data() + layout.fixedOffset(), 16);
	EXPECT_EQ(alpha[0], 1.0f);
	EXPECT_EQ(alpha[1], 96.0f);
	EXPECT_EQ(alpha[2], 7.0f);
}

TEST(RetailShaderTest, BytecodeHashSeparatesPrograms)
{
	const auto first = skinnedVertexShader();
	auto second = first;
	second[1] ^= 1u;
	EXPECT_EQ(bytecodeHash(first), bytecodeHash(skinnedVertexShader()));
	EXPECT_NE(bytecodeHash(first), bytecodeHash(second));
}

TEST(RetailShaderTest, ClipVariantWritesClipDistancesFromTheBlockAfterTheFixedState)
{
	Options clip;
	clip.clipPlanes = true;
	std::string error;
	const auto vertex = translate(skinnedVertexShader(), clip, error);
	ASSERT_TRUE(vertex) << error;
	EXPECT_TRUE(contains(vertex->text, "vec4 bumpLuminance[8]; vec4 clipPlanes[6]; } U;"));
	EXPECT_TRUE(contains(vertex->text, "out float gl_ClipDistance[6];"));
	EXPECT_TRUE(contains(vertex->text, "\tgl_ClipDistance[0] = dot(U.clipPlanes[0], p);\n"));
	EXPECT_TRUE(contains(vertex->text, "\tgl_ClipDistance[5] = dot(U.clipPlanes[5], p);\n"));
	EXPECT_LT(vertex->text.find("gl_Position = p;"), vertex->text.find("gl_ClipDistance[0] ="));
	EXPECT_FALSE(contains(translated(skinnedVertexShader()).text, "gl_ClipDistance"));
	EXPECT_FALSE(contains(translated(skinnedVertexShader()).text, "clipPlanes"));
	const auto pixel = translate(killingPixelShader(2), clip, error);
	ASSERT_TRUE(pixel) << error;
	EXPECT_FALSE(contains(pixel->text, "clipPlanes"));
	EXPECT_FALSE(contains(pixel->text, "gl_ClipDistance"));
	EXPECT_EQ(uniformClipBytes, 96u);
}

TEST(RetailShaderTest, MslContractComesFromTheStageAndTextureSlotMask)
{
	const auto pixel = translated(killingPixelShader(2));
	EXPECT_EQ(textureSlotMask(pixel.shaderInterface), 1u);
	const auto contract = mslContract(true, 0x5u);
	EXPECT_TRUE(contract.pixel);
	ASSERT_EQ(contract.resources.size(), 4u);
	EXPECT_EQ(contract.resources[0].binding, glslPixelConstantBinding);
	EXPECT_EQ(contract.resources[0].index, mslPixelConstantBuffer);
	EXPECT_EQ(contract.resources[1].binding, glslPixelInstanceBinding);
	EXPECT_EQ(contract.resources[1].index, mslPixelInstanceBuffer);
	EXPECT_EQ(contract.resources[2].binding, glslPixelTextureBinding);
	EXPECT_EQ(contract.resources[2].index, 0u);
	EXPECT_EQ(contract.resources[3].binding, glslPixelTextureBinding + 2);
	EXPECT_EQ(contract.resources[3].index, 2u);
	const auto vertex = mslContract(false, 0x8u);
	ASSERT_EQ(vertex.resources.size(), 3u);
	EXPECT_EQ(vertex.resources[0].index, mslVertexConstantBuffer);
	EXPECT_EQ(vertex.resources[1].binding, glslVertexInstanceBinding);
	EXPECT_EQ(vertex.resources[1].index, mslVertexInstanceBuffer);
	EXPECT_EQ(vertex.resources[2].binding, glslVertexTextureBinding + 3);
	EXPECT_EQ(vertex.resources[2].index, 3u);
	EXPECT_EQ(textureSlotMask(translated(skinnedVertexShader()).shaderInterface), 0u);
}
