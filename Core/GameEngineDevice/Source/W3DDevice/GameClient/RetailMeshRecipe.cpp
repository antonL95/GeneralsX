#include "W3DDevice/GameClient/RetailMeshRecipe.h"

#include "RetailShader/PackRegisters.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace RetailFX
{
bool RetailMeshRecipe::Stage::Rebuild(const RecipeStage &stage, const RetailShader::FixedState &fixed,
	const MeshEffectParams &shared)
{
	if (!program.Reset(stage.program, stage.plan, shared))
		return false;

	Registers values = program.Shared_Registers();
	const auto &varying = program.Member_Registers();
	for (unsigned reg = 0; reg < stage.layout.floatRegisters; ++reg)
		if (varying[reg] && std::ranges::find(stage.slots, reg) == stage.slots.end())
			return false;
	for (unsigned reg : stage.slots)
		values.floats[reg] = {};

	slots.assign(stage.slots.begin(), stage.slots.end());
	RetailShader::packRegistersInto(stage.layout, reinterpret_cast<const float (*)[4]>(values.floats.data()),
		values.booleans.data(), fixed, uniforms);
	return true;
}

bool RetailMeshRecipe::Stage::Update_Shared(const RecipeStage &stage, const RetailShader::FixedState &fixed,
	const MeshEffectParams &shared)
{
	if (!program.Update_Shared(shared))
		return false;
	Registers values = program.Shared_Registers();
	for (unsigned reg : slots)
		values.floats[reg] = {};
	RetailShader::packRegistersInto(stage.layout, reinterpret_cast<const float (*)[4]>(values.floats.data()),
		values.booleans.data(), fixed, uniforms);
	return true;
}

bool RetailMeshRecipe::Stage::Pack(const MeshEffectParams &member, std::vector<float> &record) const
{
	return program.PackSlots(member, slots, record);
}

std::optional<RetailMeshRecipe> RetailMeshRecipe::Build(const RecipeStage &vertexStage, const RecipeStage &pixelStage,
	const RetailShader::FixedState &fixed, const MeshEffectParams &shared)
{
	std::optional<RetailMeshRecipe> recipe(std::in_place);
	if (!recipe->Rebuild(vertexStage, pixelStage, fixed, shared))
		recipe.reset();
	return recipe;
}

bool RetailMeshRecipe::Rebuild(const RecipeStage &vertexStage, const RecipeStage &pixelStage,
	const RetailShader::FixedState &fixed, const MeshEffectParams &shared)
{
	return vertex.Rebuild(vertexStage, {}, shared) && pixel.Rebuild(pixelStage, fixed, shared);
}

bool RetailMeshRecipe::Update_Shared(const RecipeStage &vertexStage, const RecipeStage &pixelStage,
	const RetailShader::FixedState &fixed, const MeshEffectParams &shared)
{
	return vertex.Update_Shared(vertexStage, {}, shared) && pixel.Update_Shared(pixelStage, fixed, shared);
}

bool RetailMeshRecipe::Pack(const MeshEffectParams &member, std::span<std::vector<float>, 2> records) const
{
	return vertex.Pack(member, records[0]) && pixel.Pack(member, records[1]);
}
FixedMeshRecipe::FixedMeshRecipe(const RetailShader::FixedDrawState &state, const RetailShader::UniformLayout &vertexLayout,
	const RetailShader::UniformLayout &pixelLayout, std::span<const unsigned> slots)
{
	Rebuild(state, vertexLayout, pixelLayout, slots);
}

void FixedMeshRecipe::Rebuild(const RetailShader::FixedDrawState &state, const RetailShader::UniformLayout &vertexLayout,
	const RetailShader::UniformLayout &pixelLayout, std::span<const unsigned> slots)
{
	memberSlots.assign(slots.begin(), slots.end());
	RetailShader::Constants vertex, pixel;
	RetailShader::fixedVertexConstants(state, vertex);
	RetailShader::fixedPixelConstants(state, pixel);
	for (const unsigned reg : memberSlots)
		std::fill(std::begin(vertex.c[reg]), std::end(vertex.c[reg]), 0.0f);
	vertex.packInto(vertexLayout, vertexUniforms);
	pixel.packInto(pixelLayout, pixelUniforms);
}

void FixedMeshRecipe::Update_Projection(const float projection[4][4])
{
	const std::size_t base = RetailShader::FixedRegister::projection * RetailShader::uniformRegisterBytes;
	if (vertexUniforms.size() < base + 4 * RetailShader::uniformRegisterBytes)
		return;
	float transposed[4][4];
	for (unsigned r = 0; r < 4; ++r)
		for (unsigned c = 0; c < 4; ++c)
			transposed[r][c] = projection[c][r];
	std::memcpy(vertexUniforms.data() + base, transposed, sizeof(transposed));
}

void FixedMeshRecipe::Pack(const RetailShader::FixedDrawState &member, std::vector<float> &record) const
{
	record.resize(Record_Size());
	Pack(member, std::span(record));
}

void FixedMeshRecipe::Pack(const RetailShader::FixedDrawState &member, std::span<float> record) const
{
	static thread_local RetailShader::Constants vertex;
	for (unsigned row = 0; row < 3; ++row)
		std::fill(std::begin(vertex.c[RetailShader::FixedRegister::normalMatrix + row]),
			std::end(vertex.c[RetailShader::FixedRegister::normalMatrix + row]), 0.0f);
	RetailShader::fixedVertexMemberConstants(member, vertex);
	auto out = record.begin();
	for (const unsigned reg : memberSlots)
		out = std::copy(std::begin(vertex.c[reg]), std::end(vertex.c[reg]), out);
}

}
