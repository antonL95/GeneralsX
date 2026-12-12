#include "RetailShader/Msl.h"
#include "RetailShader/Translator.h"
#include "WW3D2/retailfx.h"
#include "WW3D2/retailfxprogram.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using namespace RetailShader;

const std::vector<uint32_t> vertexSumOfEight = {
	0xfffe0101,
	0x00000001, 0x800f0000, 0xa0e40000,
	0x00000002, 0x800f0000, 0x80e40000, 0xa0e40001,
	0x00000002, 0x800f0000, 0x80e40000, 0xa0e40002,
	0x00000002, 0x800f0000, 0x80e40000, 0xa0e40003,
	0x00000002, 0x800f0000, 0x80e40000, 0xa0e40004,
	0x00000002, 0x800f0000, 0x80e40000, 0xa0e40005,
	0x00000002, 0x800f0000, 0x80e40000, 0xa0e40006,
	0x00000002, 0x800f0000, 0x80e40000, 0xa0e40007,
	0x00000002, 0x800f0000, 0x80e40000, 0x90e40000,
	0x00000001, 0xc00f0000, 0x80e40000,
	0x0000ffff,
};

const std::vector<uint32_t> pixelSumOfTwo = {
	0xffff0200,
	0x02000001, 0x800f0000, 0xa0e40000,
	0x03000002, 0x800f0000, 0x80e40000, 0xa0e40001,
	0x02000001, 0x800f0800, 0x80e40000,
	0x0000ffff,
};

const std::vector<uint32_t> vertexRelative = {
	0xfffe0101,
	0x00000001, 0xb0010000, 0x90e40000,
	0x00000001, 0x800f0000, 0xa0e42000,
	0x00000001, 0xc00f0000, 0x80e40000,
	0x0000ffff,
};

const std::vector<uint32_t> vertexDeclaresFifteen = {
	0xfffe0200,
	0x0200001f, 0x80000000, 0x900f0000,
	0x0200001f, 0x80000005, 0x900f000f,
	0x02000001, 0x800f0000, 0xa0e40000,
	0x03000002, 0x800f0000, 0x80e40000, 0x90e4000f,
	0x02000001, 0xc00f0000, 0x90e40000,
	0x0000ffff,
};

const std::vector<uint32_t> vertexMatrix = {
	0xfffe0101,
	0x00000014, 0xc00f0000, 0x90e40000, 0xa0e40000,
	0x0000ffff,
};

Options instanced(std::initializer_list<unsigned> registers)
{
	Options options;
	for (const unsigned index : registers)
		options.instance.floats.set(index);
	return options;
}

std::optional<Translation> translateOk(const std::vector<uint32_t> &tokens, const Options &options)
{
	std::string error;
	auto translation = translate(tokens, options, error);
	EXPECT_TRUE(translation) << error;
	return translation;
}

struct BlockReads
{
	std::set<uint32_t> uniformRegisters;
	unsigned instanceLoads = 0;
	bool flatInput = false;
	bool flatOutput = false;
};

BlockReads blockReads(const std::vector<uint32_t> &words)
{
	BlockReads result;
	std::map<uint32_t, uint32_t> constants, bindings, variables;
	std::map<uint32_t, uint32_t> locations;
	std::set<uint32_t> flat;
	const auto scan = [&](const auto &visit) {
		for (size_t at = 5; at < words.size(); at += words[at] >> 16)
			visit(words[at] & 0xffffu, words.data() + at + 1);
	};
	scan([&](uint32_t opcode, const uint32_t *operand) {
		if (opcode == 71 && operand[1] == 33)
			bindings[operand[0]] = operand[2];
		else if (opcode == 71 && operand[1] == 30)
			locations[operand[0]] = operand[2];
		else if (opcode == 71 && operand[1] == 14)
			flat.insert(operand[0]);
		else if (opcode == 43)
			constants[operand[1]] = operand[2];
		else if (opcode == 59)
			variables[operand[1]] = operand[2];
	});
	for (const auto &[id, storage] : variables)
		if (flat.count(id) && locations.count(id) && locations.at(id) == instanceVaryingLocation)
			(storage == 1 ? result.flatInput : result.flatOutput) = true;
	scan([&](uint32_t opcode, const uint32_t *operand) {
		if (opcode != 65 || !bindings.count(operand[2]))
			return;
		const uint32_t binding = bindings.at(operand[2]);
		if (binding == glslVertexInstanceBinding || binding == glslPixelInstanceBinding)
			++result.instanceLoads;
		else if (binding <= 1 && constants.at(operand[3]) == 0 && constants.count(operand[4]))
			result.uniformRegisters.insert(constants.at(operand[4]));
	});
	return result;
}

uint64_t fingerprint(const Translation &translation)
{
	uint64_t hash = 0xcbf29ce484222325ull;
	const auto mix = [&](uint64_t value) { hash = (hash ^ value) * 0x100000001b3ull; };
	for (const uint32_t word : translation.spirv)
		mix(word);
	for (const char character : translation.text)
		mix(static_cast<uint8_t>(character));
	return hash;
}

TEST(RetailShaderInstanceRegisters, EmptySetIsUnchanged)
{
	const std::vector<std::pair<std::vector<uint32_t>, uint64_t>> expected = {
		{vertexSumOfEight, 0xa7f8abd007e615f2ull},
		{pixelSumOfTwo, 0xdc13157b3d2e776dull},
		{vertexRelative, 0xc3722654743cc198ull},
		{vertexDeclaresFifteen, 0x49af68c8b6257842ull},
	};
	for (const auto &[tokens, hash] : expected)
	{
		Options options;
		options.instance.blockRegisters = 64;
		const auto translation = translateOk(tokens, options);
		ASSERT_TRUE(translation);
		EXPECT_EQ(fingerprint(*translation), hash) << std::hex << fingerprint(*translation);
		EXPECT_EQ(translation->shaderInterface.instanceSlots, 0u);
		EXPECT_FALSE(translation->shaderInterface.instanceIndex);
	}
}

TEST(RetailShaderInstanceRegisters, RedirectsOnlyTheSet)
{
	Options options = instanced({4, 5, 6, 40});
	options.instance.forwardIndex = true;
	const auto translation = translateOk(vertexSumOfEight, options);
	ASSERT_TRUE(translation);
	const auto &shaderInterface = translation->shaderInterface;
	EXPECT_EQ(shaderInterface.instanceSlots, 3u);
	EXPECT_EQ(shaderInterface.instanceRegisters, instanced({4, 5, 6}).instance.floats);
	EXPECT_TRUE(shaderInterface.instanceIndex);
	EXPECT_TRUE(shaderInterface.instanceRefusal.empty());
	const auto reads = blockReads(translation->spirv);
	EXPECT_EQ(reads.uniformRegisters, (std::set<uint32_t>{0, 1, 2, 3, 7}));
	EXPECT_EQ(reads.instanceLoads, 3u);
	EXPECT_TRUE(reads.flatOutput);
	EXPECT_NE(translation->text.find("I.regs[gx_instance * 3u + 2u]"), std::string::npos) << translation->text;
	EXPECT_NE(translation->text.find("binding = 34"), std::string::npos);
	std::string error;
	const auto msl = mslFromSpirv(translation->spirv, mslContract(false, 0), error);
	ASSERT_TRUE(msl) << error;
	EXPECT_NE(msl->text.find("[[buffer(1)]]"), std::string::npos) << msl->text;
	EXPECT_NE(msl->text.find("[[buffer(2)]]"), std::string::npos) << msl->text;
}

TEST(RetailShaderInstanceRegisters, VertexKeepsTheIndexToItselfWithoutAPixelPartner)
{
	const auto translation = translateOk(vertexSumOfEight, instanced({4}));
	ASSERT_TRUE(translation);
	EXPECT_TRUE(translation->shaderInterface.instanceIndex);
	EXPECT_FALSE(blockReads(translation->spirv).flatOutput);
	EXPECT_EQ(translation->text.find("out_instance"), std::string::npos) << translation->text;
}

TEST(RetailShaderInstanceRegisters, VertexForwardsTheIndexForThePixelStage)
{
	Options options;
	options.instance.forwardIndex = true;
	const auto translation = translateOk(vertexSumOfEight, options);
	ASSERT_TRUE(translation);
	EXPECT_EQ(translation->shaderInterface.instanceSlots, 0u);
	EXPECT_TRUE(translation->shaderInterface.instanceIndex);
	const auto reads = blockReads(translation->spirv);
	EXPECT_EQ(reads.instanceLoads, 0u);
	EXPECT_TRUE(reads.flatOutput);
	EXPECT_NE(translation->text.find("location = 23) flat out uint"), std::string::npos) << translation->text;
}

TEST(RetailShaderInstanceRegisters, PixelReadsFlatIndex)
{
	const auto translation = translateOk(pixelSumOfTwo, instanced({1}));
	ASSERT_TRUE(translation);
	EXPECT_EQ(translation->shaderInterface.instanceSlots, 1u);
	EXPECT_TRUE(translation->shaderInterface.instanceIndex);
	const auto reads = blockReads(translation->spirv);
	EXPECT_EQ(reads.uniformRegisters, (std::set<uint32_t>{0}));
	EXPECT_EQ(reads.instanceLoads, 1u);
	EXPECT_TRUE(reads.flatInput);
	EXPECT_NE(translation->text.find("location = 23) flat in uint"), std::string::npos) << translation->text;
	EXPECT_NE(translation->text.find("binding = 35"), std::string::npos);
	std::string error;
	const auto msl = mslFromSpirv(translation->spirv, mslContract(true, 0), error);
	ASSERT_TRUE(msl) << error;
	EXPECT_NE(msl->text.find("[[buffer(1)]]"), std::string::npos) << msl->text;
}

TEST(RetailShaderInstanceRegisters, MatrixRowsAreReadRegisters)
{
	const auto translation = translateOk(vertexMatrix, instanced({1}));
	ASSERT_TRUE(translation);
	EXPECT_EQ(translation->shaderInterface.instanceSlots, 1u);
	EXPECT_EQ(translation->shaderInterface.floatConstantsUsed, 4u);
}

TEST(RetailShaderInstanceRegisters, RelativeAddressingRefused)
{
	const auto translation = translateOk(vertexRelative, instanced({4}));
	ASSERT_TRUE(translation);
	EXPECT_EQ(translation->shaderInterface.instanceSlots, 0u);
	EXPECT_NE(translation->shaderInterface.instanceRefusal.find("relative"), std::string::npos);
	EXPECT_EQ(blockReads(translation->spirv).instanceLoads, 0u);
}

TEST(RetailShaderInstanceRegisters, RelativeAddressingRedirectsAnInstancedRange)
{
	const auto translation = translateOk(vertexRelative, instanced({0, 1, 2}));
	ASSERT_TRUE(translation);
	EXPECT_TRUE(translation->shaderInterface.instanceRefusal.empty());
	EXPECT_EQ(translation->shaderInterface.instanceSlots, 3u);
	EXPECT_EQ(translation->shaderInterface.instanceRegisters, instanced({0, 1, 2}).instance.floats);
	EXPECT_EQ(blockReads(translation->spirv).instanceLoads, 1u);
	EXPECT_NE(translation->text.find("if (i >= 0 && i <= 2) return I.regs[gx_instance * 3u + uint(i + 0)]"),
		std::string::npos) << translation->text;
}

TEST(RetailShaderInstanceRegisters, DeclaredV15Refused)
{
	const auto translation = translateOk(vertexDeclaresFifteen, instanced({0}));
	ASSERT_TRUE(translation);
	EXPECT_EQ(translation->shaderInterface.instanceSlots, 0u);
	EXPECT_FALSE(translation->shaderInterface.instanceIndex);
	EXPECT_NE(translation->shaderInterface.instanceRefusal.find("v15"), std::string::npos);
}

constexpr std::string_view instancedNames[] = {"World", "DirectionalLight", "PointLight", "AmbientLightColor",
	"ColorAmbient", "ColorDiffuse", "ColorSpecular", "ColorEmissive", "Shininess", "Opacity", "OpacityOverride"};

std::vector<uint8_t> readFile(const std::filesystem::path &path)
{
	std::ifstream file(path, std::ios::binary);
	return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

TEST(RetailShaderInstanceRegisters, ListsSelectedEffectPrograms)
{
	const char *folder = std::getenv("GENERALSX_TEST_EFFECTS_DIR");
	if (!folder)
		GTEST_SKIP() << "GENERALSX_TEST_EFFECTS_DIR is not set";
	struct Selected
	{
		const char *file;
		const char *technique;
		unsigned pass;
		const char *vertexArray;
		unsigned vertexVariant;
		const char *pixelArray;
		unsigned pixelVariant;
	};
	std::vector<Selected> selected = {
		{"shaders_compiled_defaultw3d.fxo", "Default", 0, "VS_Array", 0, "PS_Array", 37},
		{"shaders_compiled_normalmapped.fxo", "Default_M", 0, "VS_M_Array", 0, "PS_M_Array", 1},
	};
	for (unsigned variant = 0; variant < 4; ++variant)
		selected.push_back({"shaders_compiled_normalmapped.fxo", "Default", 0, "VS_Array", 0, "PS_Array", variant});
	selected.push_back({"shaders_compiled_normalmapped.fxo", "Default", 1, "VS1_Array", 0, "PS1_Array", 1});
	for (const auto &choice : selected)
	{
		std::string error;
		const auto effect = RetailFX::parse(readFile(std::filesystem::path(folder) / choice.file), error);
		ASSERT_TRUE(effect) << error;
		for (const bool vertex : {true, false})
		{
			const std::string_view array = vertex ? choice.vertexArray : choice.pixelArray;
			const unsigned variant = vertex ? choice.vertexVariant : choice.pixelVariant;
			const auto parameter = std::find_if(effect->parameters.begin(), effect->parameters.end(),
				[&](const auto &item) { return item.value.name == array; });
			ASSERT_NE(parameter, effect->parameters.end()) << array;
			const auto object = parameter->value.elements.at(variant).object;
			ASSERT_TRUE(object);
			const auto program = RetailFX::readProgram(effect->objects.at(*object), vertex);
			ASSERT_TRUE(program) << array;
			Options options;
			std::string names;
			for (const auto &binding : program->bindings)
			{
				names += binding.name + "@" + std::to_string(binding.bank) + ":" + std::to_string(binding.first) + "+" +
					std::to_string(binding.count) + " ";
				if (binding.bank == 2 && std::find(std::begin(instancedNames), std::end(instancedNames), binding.name) !=
					std::end(instancedNames))
					for (unsigned i = 0; i < binding.count; ++i)
						options.instance.floats.set(binding.first + i);
			}
			for (const auto &instruction : program->instructions)
				if (instruction.output.bank == 4)
					options.instance.floats.set(instruction.output.offset / 4);
			const auto translation = translate(program->tokens, options, error);
			ASSERT_TRUE(translation) << array << ": " << error;
			std::printf("%s %s pass %u %s[%u] K=%u preshader=%zu %s| %s\n", choice.file, choice.technique, choice.pass,
				std::string(array).c_str(), variant, translation->shaderInterface.instanceSlots, program->instructions.size(),
				translation->shaderInterface.instanceRefusal.c_str(), names.c_str());
			EXPECT_TRUE(translation->shaderInterface.instanceRefusal.empty()) << array;
			if (vertex)
			{
				EXPECT_GT(translation->shaderInterface.instanceSlots, 0u) << array;
			}
		}
	}
}

}
