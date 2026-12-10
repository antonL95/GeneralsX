#include "retailfxprogram.h"
#include "w3dfxmaterial.h"

#include <gtest/gtest.h>

#include <bit>
#include <string>
#include <vector>

namespace
{
using namespace RetailFX;

Register value(float seed)
{
	return {seed, seed + 0.25f, seed + 0.5f, seed + 0.75f};
}

MeshEffectParams params(const W3dFx::Material *material)
{
	MeshEffectParams result;
	for (unsigned i = 0; i < 4; ++i)
	{
		result.world[i] = value(10.0f + i);
		result.view[i] = value(20.0f + i);
		result.projection[i] = value(30.0f + i);
		result.inverseView[i] = value(40.0f + i);
		result.worldToShadow[i] = value(50.0f + i);
		result.fog[i] = value(60.0f + i);
	}
	for (unsigned i = 0; i < result.directional.size(); ++i)
		result.directional[i] = value(70.0f + i);
	for (unsigned i = 0; i < result.point.size(); ++i)
		result.point[i] = value(80.0f + i);
	result.shroud = value(1.0f);
	result.ambientLight = value(2.0f);
	result.diffuseColor = value(3.0f);
	result.colorAmbient = value(4.0f);
	result.colorDiffuse = value(5.0f);
	result.colorSpecular = value(6.0f);
	result.colorEmissive = value(7.0f);
	result.cloud = value(8.0f);
	result.shininess = 9.0f;
	result.opacity = 0.5f;
	result.opacityOverride = 0.25f;
	result.shadowTexel = 0.125f;
	result.hasShininess = true;
	result.useShadows = true;
	result.material = material;
	return result;
}

struct Named
{
	const char *name;
	unsigned count;
	std::vector<Register> expected;
};

Program program(const std::vector<Named> &names)
{
	Program result;
	unsigned first = 0;
	for (const Named &named : names)
	{
		result.bindings.push_back({named.name, 2, first, named.count, {}});
		first += named.count;
	}
	return result;
}

W3dFx::Material material()
{
	W3dFx::Material result;
	result.properties["BumpScale"] = 3.5f;
	result.properties["SpecularColor"] = W3dFx::Float3{0.1f, 0.2f, 0.3f};
	result.properties["Tint"] = W3dFx::Float4{0.4f, 0.5f, 0.6f, 0.7f};
	result.properties["Shininess"] = 77.0f;
	result.properties["ShadowInfo"] = 66.0f;
	return result;
}

TEST(RetailFxParamPlan, EveryNameWritesItsParameter)
{
	const W3dFx::Material fx = material();
	const MeshEffectParams values = params(&fx);
	const std::vector<Named> names = {
		{"World", 3, {values.world[0], values.world[1], values.world[2]}},
		{"View", 4, {values.view[0], values.view[1], values.view[2], values.view[3]}},
		{"Projection", 4, {values.projection[0], values.projection[1], values.projection[2], values.projection[3]}},
		{"ViewI", 3, {values.inverseView[0], values.inverseView[1], values.inverseView[2]}},
		{"Shroud", 1, {values.shroud}},
		{"ShadowInfo", 5, {values.worldToShadow[0], values.worldToShadow[1], values.worldToShadow[2],
			values.worldToShadow[3], {0.0f, 0.0f, 0.125f, 0.125f}}},
		{"Fog", 3, {values.fog[0], values.fog[1], values.fog[2]}},
		{"DirectionalLight", 6, {values.directional[0], values.directional[1], values.directional[2],
			values.directional[3], values.directional[4], values.directional[5]}},
		{"PointLight", 2, {values.point[0], values.point[1]}},
		{"AmbientLightColor", 1, {values.ambientLight}},
		{"DiffuseColor", 1, {values.diffuseColor}},
		{"ColorAmbient", 1, {values.colorAmbient}},
		{"ColorDiffuse", 1, {values.colorDiffuse}},
		{"ColorSpecular", 1, {values.colorSpecular}},
		{"ColorEmissive", 1, {values.colorEmissive}},
		{"Shininess", 1, {{9.0f, 0.0f, 0.0f, 0.0f}}},
		{"Opacity", 1, {{0.5f, 0.0f, 0.0f, 0.0f}}},
		{"OpacityOverride", 1, {{0.25f, 0.0f, 0.0f, 0.0f}}},
		{"HouseColorEnable", 1, {{}}},
		{"Cloud", 1, {values.cloud}},
		{"BumpScale", 1, {{3.5f, 0.0f, 0.0f, 0.0f}}},
		{"SpecularColor", 1, {{0.1f, 0.2f, 0.3f, 0.0f}}},
		{"Tint", 1, {{0.4f, 0.5f, 0.6f, 0.7f}}},
		{"Nobody", 1, {{}}},
	};
	const Program source = program(names);
	Registers registers;
	ASSERT_TRUE(fillRegisters(source, planFor(source), values, registers));
	for (std::size_t i = 0; i < names.size(); ++i)
		for (unsigned r = 0; r < names[i].count; ++r)
			EXPECT_EQ(registers.floats[source.bindings[i].first + r], names[i].expected[r]) << names[i].name << " " << r;
}

TEST(RetailFxParamPlan, AbsentShadowsAndShininessFallBackToTheMaterial)
{
	const W3dFx::Material fx = material();
	MeshEffectParams values = params(&fx);
	values.useShadows = false;
	values.hasShininess = false;
	const Program source = program({{"ShadowInfo", 1, {}}, {"Shininess", 1, {}}});
	Registers registers;
	ASSERT_TRUE(fillRegisters(source, planFor(source), values, registers));
	EXPECT_EQ(registers.floats[0][0], 66.0f);
	EXPECT_EQ(registers.floats[1][0], 77.0f);
}

TEST(RetailFxParamPlan, DefaultsStayWhereNothingWrites)
{
	Program source = program({{"Nobody", 1, {}}});
	source.bindings[0].defaults = {std::bit_cast<uint32_t>(1.5f), std::bit_cast<uint32_t>(2.5f)};
	source.bindings.push_back({"Flag", 0, 3, 1, {1}});
	Registers registers;
	ASSERT_TRUE(fillRegisters(source, planFor(source), params(nullptr), registers));
	EXPECT_EQ(registers.floats[0], (Register{1.5f, 2.5f, 0.0f, 0.0f}));
	EXPECT_EQ(registers.booleans[3], 1);
}

TEST(RetailFxParamPlan, PreshaderReadsPlannedInputsAndItsOutputsAreInstanced)
{
	Program source = program({{"ColorDiffuse", 1, {}}, {"World", 4, {}}, {"Shroud", 1, {}}});
	source.inputs.push_back({"ColorAmbient", 2, 0, 1, {}});
	Instruction move{};
	move.operation = 0x100;
	move.components = 4;
	move.inputs[0] = {2, 0};
	move.output = {4, 40};
	source.instructions.push_back(move);
	const ParamPlan plan = planFor(source);
	Registers registers;
	ASSERT_TRUE(fillRegisters(source, plan, params(nullptr), registers));
	EXPECT_EQ(registers.floats[10], value(4.0f));
	const auto instanced = instancedRegisters(source, plan);
	std::bitset<256> expected;
	for (const unsigned reg : {0u, 1u, 2u, 3u, 4u, 10u})
		expected.set(reg);
	EXPECT_EQ(instanced, expected);
}
}
