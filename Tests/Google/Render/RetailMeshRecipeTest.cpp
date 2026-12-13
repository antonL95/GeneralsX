#include "W3DDevice/GameClient/RetailMeshRecipe.h"
#include "RenderMeshGroups.h"
#include "RetailShader/PackRegisters.h"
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
		const unsigned slots[] = {0, 4, 6, 11};
		std::vector<float> slotRecord;
		ASSERT_TRUE(recipe->PackSlots(member, slots, slotRecord));
		ASSERT_EQ(slotRecord.size(), 16u);
		for (std::size_t s = 0; s < 4; ++s)
			EXPECT_EQ(std::memcmp(&full.floats[slots[s]], &slotRecord[s * 4], sizeof(Register)), 0) << i << ":" << s;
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
TEST(RetailMeshRecipe, OneRecipePerGroupPerFrame)
{
	Program vertex;
	vertex.bindings = {{"View", 2, 0, 4, {}}, {"World", 2, 4, 4, {}}, {"DiffuseColor", 2, 8, 1, {}}};
	Program pixel;
	pixel.bindings = {{"Opacity", 2, 0, 1, {}}, {"Shroud", 2, 1, 1, {}}};
	const auto vertexPlan = planFor(vertex);
	const auto pixelPlan = planFor(pixel);
	const RetailShader::UniformLayout vertexLayout{9}, pixelLayout{2};
	const std::array<unsigned, 4> vertexSlots{4, 5, 6, 7};
	const std::array<unsigned, 1> pixelSlots{0};
	const RecipeStage vertexStage{vertex, vertexPlan, vertexLayout, vertexSlots};
	const RecipeStage pixelStage{pixel, pixelPlan, pixelLayout, pixelSlots};
	RetailShader::FixedState fixed;
	fixed.alphaTest[1] = 96.0f;

	Render::FirstSeenTable<unsigned, RetailMeshRecipe> recipes;
	for (unsigned frame = 0; frame < 2; ++frame)
	{
		for (unsigned member = 0; member < 28; ++member)
		{
			MeshEffectParams params;
			params.diffuseColor = {frame ? 0.75f : 0.25f, 0.5f, 1, 1};
			params.world[0] = {1, 0, 0, float(member)};
			params.opacity = float(member) / 32.0f;
			params.shroud = {0.25f, 0.5f, 0.75f, 1};
			auto *entry = recipes.Find(0);
			if (!entry)
			{
				auto recipe = RetailMeshRecipe::Build(vertexStage, pixelStage, fixed, params);
				ASSERT_TRUE(recipe);
				entry = &recipes.Insert(0, std::move(*recipe));
			}
			else if (member == 0)
				ASSERT_TRUE(entry->state.Update_Shared(vertexStage, pixelStage, fixed, params));
			const auto &recipe = entry->state;
			std::array<std::vector<float>, 2> packed;
			ASSERT_TRUE(recipe.Pack(params, packed));
			const auto verify = [&](const RecipeStage &stage, std::span<const std::uint8_t> uniforms,
				const std::vector<float> &record, const RetailShader::FixedState &fixedState) {
				Registers values;
				ASSERT_TRUE(fillRegisters(stage.program, stage.plan, params, values));
				std::vector<float> expected;
				for (const unsigned slot : stage.slots)
				{
					expected.insert(expected.end(), values.floats[slot].begin(), values.floats[slot].end());
					values.floats[slot] = {};
				}
				ASSERT_EQ(record.size(), expected.size());
				EXPECT_EQ(std::memcmp(record.data(), expected.data(), record.size() * sizeof(float)), 0);
				std::vector<std::uint8_t> full;
				RetailShader::packRegistersInto(stage.layout, reinterpret_cast<const float (*)[4]>(values.floats.data()),
					values.booleans.data(), fixedState, full);
				EXPECT_TRUE(std::ranges::equal(uniforms, full));
			};
			verify(vertexStage, recipe.Vertex_Uniforms(), packed[0], {});
			verify(pixelStage, recipe.Pixel_Uniforms(), packed[1], fixed);
		}
		ASSERT_EQ(recipes.Size(), 1u);
		EXPECT_EQ(recipes[0].members, (frame + 1) * 28u);
	}
}

TEST(RetailMeshRecipe, RecordEqualsTheFullFixedPath)
{
	using namespace RetailShader;
	FixedDrawState group;
	for (unsigned i = 0; i < 4; ++i)
	{
		group.view[i][i] = group.world[i][i] = group.projection[i][i] = 1.0f;
		for (auto &texture : group.texture)
			texture[i][i] = 1.0f;
	}
	group.viewport[2] = 640.0f;
	group.viewport[3] = 480.0f;
	group.lights.resize(1);
	group.lights[0].type = 1;
	group.lights[0].direction[2] = -1.0f;
	const UniformLayout vertexLayout{FixedRegister::vertexCount}, pixelLayout{FixedRegister::pixelCount};
	const auto varying = fixedInstanceRegisters(group);
	std::vector<unsigned> slots;
	for (unsigned reg = 0; reg < varying.size(); ++reg)
		if (varying[reg])
			slots.push_back(reg);

	for (unsigned frame = 0; frame < 2; ++frame)
	{
		group.texture[0][3][0] = 0.25f * frame;
		FixedMeshRecipe recipe(group, vertexLayout, pixelLayout, slots);
		for (unsigned n = 0; n < 28; ++n)
		{
			auto member = group;
			member.world[3][0] = float(n);
			member.world[0][0] = n % 2 ? 1.0f : 0.0f;
			member.material[0][0] = n % 2 ? 0.75f : 0.25f;
			member.material[0][3] = float(n) / 32.0f;
			member.lights[0].position[0] = float(n) * 0.5f;
			member.lights[0].diffuse[1] = float(n) / 32.0f;
			member.render[139] = 0x00101010u + n;
			Constants vs, ps;
			fixedVertexConstants(member, vs);
			fixedPixelConstants(member, ps);
			std::vector<float> expected;
			for (const unsigned reg : slots)
			{
				expected.insert(expected.end(), std::begin(vs.c[reg]), std::end(vs.c[reg]));
				std::fill(std::begin(vs.c[reg]), std::end(vs.c[reg]), 0.0f);
			}
			std::vector<float> packed;
			recipe.Pack(member, packed);
			ASSERT_EQ(packed.size(), expected.size());
			EXPECT_EQ(std::memcmp(packed.data(), expected.data(), packed.size() * sizeof(float)), 0);
			EXPECT_TRUE(std::ranges::equal(recipe.Vertex_Uniforms(), vs.pack(vertexLayout)));
			EXPECT_TRUE(std::ranges::equal(recipe.Pixel_Uniforms(), ps.pack(pixelLayout)));
		}
	}
}

TEST(RetailMeshRecipe, EqualViewBlocksShareOneIdUntilThePassEnds)
{
	Render::BlockIds ids;
	const std::array<std::uint32_t, 3> first{1, 2, 3}, second{1, 2, 4};
	EXPECT_EQ(ids.Id(first), 0u);
	EXPECT_EQ(ids.Id(first), 0u);
	EXPECT_EQ(ids.Id(second), 1u);
	EXPECT_EQ(ids.Id(first), 0u);
	ids.Clear();
	EXPECT_EQ(ids.Id(second), 0u);
}

}
