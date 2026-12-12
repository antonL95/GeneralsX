#include "retailfxprogram.h"
#include "w3dfxmaterial.h"

#include <gtest/gtest.h>

#include <cstring>

namespace
{
using namespace RetailFX;

TEST(RetailMeshRecipe, RecordEqualsTheFullEffectPath)
{
	Program program;
	program.bindings = {
		{"World", 2, 0, 4, {}}, {"ColorDiffuse", 2, 4, 1, {}}, {"Fog", 2, 5, 1, {}},
		{"OpacityOverride", 2, 6, 1, {}}, {"HouseColorEnable", 2, 7, 1, {}},
		{"ShadowInfo", 2, 8, 1, {}}, {"Tint", 2, 9, 1, {}},
	};
	program.inputs = {
		{"PointLight", 2, 0, 1, {}}, {"Shroud", 2, 1, 1, {}}, {"ColorAmbient", 2, 2, 1, {}},
	};
	program.literals = {2, 3, 4, 5};
	program.instructions = {
		{0x205, 4, false, {{{2, 4}, {1, 0}}}, {7, 0}},
		{0x204, 4, false, {{{7, 0}, {2, 0}}}, {4, 44}},
		{0x100, 1, true, {{{1, 0}}}, {4, 18}},
		{0x500, 4, false, {{{4, 16}, {2, 8}}}, {4, 45}},
		{0x100, 4, false, {{{2, 4}}}, {7, 0}},
		{0x205, 4, false, {{{7, 0}, {4, 20}}}, {4, 48}},
		{0x100, 1, true, {{{4, 48}}}, {4, 46}},
	};
	const auto plan = planFor(program);
	W3dFx::Material material;
	material.properties["Tint"] = W3dFx::Float4{0.25f, 0.5f, 0.75f, 1.0f};
	MeshEffectParams shared;
	shared.material = &material;
	shared.fog[0] = {0.25f, 0.5f, 0.75f, 1.0f};
	shared.shroud = {0.125f, 0.5f, -0.75f, 1.0f};
	const auto recipe = RegisterRecipe::Build(program, plan, shared);
	ASSERT_TRUE(recipe);
	EXPECT_EQ(recipe->Member_Instructions(), 2u);
	for (unsigned i = 0; i < 28; ++i)
	{
		auto member = shared;
		member.world[0] = {1, 0, 0, float(i)};
		member.colorDiffuse = i % 2 ? Register{0.75f, 0.25f, 0.125f, 1.0f} : Register{0.125f, 0.25f, 0.75f, 1.0f};
		member.point[0] = {float(i) / 32.0f, 0.5f, 0.75f, 0.125f};
		member.colorAmbient = {float(i), 0.25f, -0.0f, 1.0f};
		member.opacityOverride = float(i) / 32.0f;
		Registers full, packed;
		ASSERT_TRUE(fillRegisters(program, plan, member, full));
		ASSERT_TRUE(recipe->Pack(member, packed));
		EXPECT_EQ(std::memcmp(&full, &packed, sizeof(full)), 0) << i;
	}
}

TEST(RetailMeshRecipe, SharedStoreOverwritesPartOfAMemberBinding)
{
	Program program;
	program.bindings = {{"ColorDiffuse", 2, 0, 1, {}}};
	program.literals = {-0.0};
	program.instructions = {{0x100, 1, true, {{{1, 0}}}, {4, 2}}};
	const auto plan = planFor(program);
	const auto recipe = RegisterRecipe::Build(program, plan, {});
	ASSERT_TRUE(recipe);
	EXPECT_EQ(recipe->Member_Instructions(), 0u);
	MeshEffectParams member;
	member.colorDiffuse = {1, 2, 3, 4};
	Registers full, packed;
	ASSERT_TRUE(fillRegisters(program, plan, member, full));
	ASSERT_TRUE(recipe->Pack(member, packed));
	EXPECT_EQ(std::memcmp(&full, &packed, sizeof(full)), 0);
}

TEST(RetailMeshRecipe, RejectsInvalidMemberArithmetic)
{
	Program program;
	program.inputs = {{"Opacity", 2, 0, 1, {}}};
	program.instructions = {{0x103, 1, true, {{{2, 0}}}, {4, 0}}};
	const auto plan = planFor(program);
	const auto recipe = RegisterRecipe::Build(program, plan, {});
	ASSERT_TRUE(recipe);
	Registers full, packed;
	EXPECT_FALSE(fillRegisters(program, plan, {}, full));
	EXPECT_FALSE(recipe->Pack({}, packed));
}
}
