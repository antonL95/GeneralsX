#include "RetailShader/FixedFunction.h"
#include "RetailShader/SpirvBuilder.h"
#include "RetailShader/Translator.h"

#include <gtest/gtest.h>

#include <array>

namespace
{

using namespace RetailShader;

constexpr std::array<std::uint32_t, 17> Vertex{
	0xfffe0200,
	0x0200001f, 0x80000000, 0x900f0000,
	0x0200001f, 0x80000003, 0x900f0001,
	0x0200001f, 0x80000005, 0x900f0002,
	0x02000001, 0xc00f0000, 0x90e40000,
	0x02000001, 0xe00f0000, 0x90e40002,
	0x0000ffff,
};

TEST(RetailShaderSkin, SkinPrologueReplacesOnlyTheSkinnedInputs)
{
	Options options;
	options.instance.skinned = true;
	std::string error;
	const auto shader = translate(Vertex, options, error);
	ASSERT_TRUE(shader) << error;
	EXPECT_TRUE(shader->shaderInterface.skinned);
	EXPECT_TRUE(shader->shaderInterface.instanceIndex);
	EXPECT_TRUE(shader->shaderInterface.instanceRefusal.empty());
	EXPECT_NE(shader->text.find("v0 = gx_skin("), std::string::npos);
	EXPECT_NE(shader->text.find("v1 = gx_skin("), std::string::npos);
	EXPECT_NE(shader->text.find("v2 = in_v2;"), std::string::npos);
}

TEST(RetailShaderSkin, InstanceBlockIsStorageIndexedByInstance)
{
	Options options;
	options.instance.skinned = true;
	std::string error;
	const auto shader = translate(Vertex, options, error);
	ASSERT_TRUE(shader) << error;
	EXPECT_NE(shader->text.find("gl_InstanceIndex"), std::string::npos);
	EXPECT_NE(shader->text.find("binding = 36"), std::string::npos);
	EXPECT_NE(shader->text.find("binding = 37"), std::string::npos);
	unsigned storageBlocks = 0;
	unsigned instanceIndices = 0;
	const auto &words = shader->spirv;
	for (std::size_t offset = 5; offset < words.size(); offset += words[offset] >> 16)
	{
		const auto opcode = static_cast<Spirv::Op>(words[offset] & 0xffffu);
		if (opcode != Spirv::Op::Decorate)
			continue;
		const auto decoration = static_cast<Spirv::Decoration>(words[offset + 2]);
		storageBlocks += decoration == Spirv::Decoration::BufferBlock;
		instanceIndices += decoration == Spirv::Decoration::BuiltIn &&
			words[offset + 3] == static_cast<unsigned>(Spirv::BuiltIn::InstanceIndex);
	}
	EXPECT_EQ(storageBlocks, 2u);
	EXPECT_EQ(instanceIndices, 1u);
}

TEST(RetailShaderSkin, SkinRefusesProgramsThatUseTheSkinInputs)
{
	auto colliding = Vertex;
	colliding[9] = 0x900f000f;
	colliding[15] = 0x90e4000f;
	Options options;
	options.instance.skinned = true;
	std::string error;
	const auto shader = translate(colliding, options, error);
	ASSERT_TRUE(shader) << error;
	EXPECT_FALSE(shader->shaderInterface.skinned);
	EXPECT_NE(shader->shaderInterface.instanceRefusal.find("v15"), std::string::npos);
}

TEST(RetailShaderSkin, FixedFunctionUsesTheSamePaletteAndSkinStream)
{
	FixedVertexKey key;
	key.normal = true;
	Options options;
	options.instance.skinned = true;
	std::string error;
	const auto shader = fixedVertexShader(key, error, options);
	ASSERT_TRUE(shader) << error;
	EXPECT_TRUE(shader->shaderInterface.skinned);
	EXPECT_NE(shader->text.find("vec4 position = gx_skin("), std::string::npos);
	EXPECT_NE(shader->text.find("vec4 gx_normal = gx_skin("), std::string::npos);
	EXPECT_NE(shader->text.find("binding = 36"), std::string::npos);
}

}
