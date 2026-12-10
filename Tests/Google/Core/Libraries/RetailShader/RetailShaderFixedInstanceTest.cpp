#include "RetailShader/FixedDraw.h"
#include "RetailShader/ShaderLibrary.h"

#include <gtest/gtest.h>

namespace
{

using namespace RetailShader;

FixedDrawState skinState(size_t lightCount, bool lighting, bool specular)
{
	FixedDrawState state;
	uint32_t stride = 0;
	std::string error;
	state.elements = *fvfElements(0x002 | 0x010 | 0x040 | 0x200, stride, error);
	state.stage[0][1] = 4;
	state.stage[0][2] = 2;
	state.stage[0][4] = 4;
	state.stage[0][5] = 2;
	state.stage[1][1] = 1;
	state.render[137] = lighting ? 1 : 0;
	state.render[29] = specular ? 1 : 0;
	state.render[141] = 1;
	state.render[145] = 1;
	state.render[146] = 2;
	state.lights.resize(lightCount);
	for (size_t i = 0; i < lightCount; ++i)
		state.lights[i].type = i == 0 ? 1 : 3;
	return state;
}

std::vector<FixedDrawState> corpus()
{
	return {skinState(0, false, false), skinState(0, true, false), skinState(1, true, false), skinState(3, true, true),
		skinState(4, true, true), skinState(2, false, false)};
}

std::bitset<floatConstantCount> expectedRegisters(size_t lightCount)
{
	std::bitset<floatConstantCount> expected;
	const auto range = [&](uint32_t first, uint32_t count) {
		for (uint32_t i = 0; i < count; ++i)
			expected.set(first + i);
	};
	range(FixedRegister::worldView, 4);
	range(FixedRegister::normalMatrix, 3);
	range(FixedRegister::materialDiffuse, 6);
	range(FixedRegister::light, static_cast<uint32_t>(lightCount) * FixedRegister::lightRegisters);
	return expected;
}

}

TEST(RetailShaderFixedInstance, LightAndMaterialRegistersInstanced)
{
	for (const auto &state : corpus())
	{
		const auto registers = fixedInstanceRegisters(state);
		EXPECT_EQ(registers, expectedRegisters(state.lights.size()));
		std::string error;
		const auto key = fixedVertexKey(state, true, error);
		ASSERT_TRUE(key) << error;
		Options plainOptions;
		const auto plain = fixedVertexShader(*key, error, plainOptions);
		ASSERT_TRUE(plain) << error;
		Options emptyOptions;
		emptyOptions.instance.floats = {};
		const auto empty = fixedVertexShader(*key, error, emptyOptions);
		ASSERT_TRUE(empty) << error;
		EXPECT_EQ(empty->text, plain->text);
		EXPECT_EQ(empty->spirv, plain->spirv);
		EXPECT_EQ(plain->shaderInterface.instanceSlots, 0u);

		Options options;
		options.instance.floats = registers;
		const auto instanced = fixedVertexShader(*key, error, options);
		ASSERT_TRUE(instanced) << error;
		EXPECT_EQ(instanced->shaderInterface.instanceRegisters, registers);
		EXPECT_EQ(instanced->shaderInterface.instanceSlots, registers.count());
		EXPECT_TRUE(instanced->shaderInterface.instanceIndex);
		EXPECT_NE(instanced->spirv, plain->spirv);
		for (uint32_t reg = 0; reg < FixedRegister::vertexCount; ++reg)
			if (registers.test(reg))
				EXPECT_EQ(instanced->text.find("U.c[" + std::to_string(reg) + "]"), std::string::npos) << reg;
		EXPECT_NE(instanced->text.find("I.regs[gx_instance * " + std::to_string(registers.count()) + "u + 0u]"),
			std::string::npos);
	}
}

TEST(RetailShaderFixedInstance, LibraryKeepsPlainAndInstancedApart)
{
	ShaderLibrary library({},
		[](std::span<const uint32_t>, const Options &, std::string &) { return std::optional<Translation>(); },
		[](Translation &, bool, std::string &) { return true; });
	const auto state = skinState(2, true, false);
	std::string error;
	const auto plain = library.fixedFor(state, false, error);
	ASSERT_TRUE(plain) << error;
	InstanceRegisters instance;
	instance.floats = fixedInstanceRegisters(state);
	const auto instanced = library.fixedFor(state, false, error, instance);
	ASSERT_TRUE(instanced) << error;
	EXPECT_EQ(plain->vertexKey, instanced->vertexKey);
	EXPECT_NE(plain->vertex, instanced->vertex);
	EXPECT_EQ(plain->pixel, instanced->pixel);
	EXPECT_NE(plain->vertex->key.options, instanced->vertex->key.options);
}
