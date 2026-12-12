#include "W3DDevice/GameClient/RetailMeshRecipe.h"

#include "RetailShader/PackRegisters.h"

#include <algorithm>
#include <utility>

namespace RetailFX
{
std::optional<RetailMeshRecipe::Stage> RetailMeshRecipe::Stage::Build(const RecipeStage &stage,
	const RetailShader::FixedState &fixed, const MeshEffectParams &shared)
{
	auto program = RegisterRecipe::Build(stage.program, stage.plan, shared);
	if (!program)
		return std::nullopt;

	Registers values = program->Shared_Registers();
	const auto &varying = program->Member_Registers();
	for (unsigned reg = 0; reg < stage.layout.floatRegisters; ++reg)
		if (varying[reg] && std::ranges::find(stage.slots, reg) == stage.slots.end())
			return std::nullopt;
	for (unsigned reg : stage.slots)
		values.floats[reg] = {};

	Stage result{std::move(*program), {stage.slots.begin(), stage.slots.end()}, {}};
	RetailShader::packRegistersInto(stage.layout, reinterpret_cast<const float (*)[4]>(values.floats.data()),
		values.booleans.data(), fixed, result.uniforms);
	return result;
}

bool RetailMeshRecipe::Stage::Pack(const MeshEffectParams &member, std::vector<float> &record) const
{
	static thread_local Registers registers;
	if (!program.Pack(member, registers))
		return false;
	record.clear();
	for (unsigned reg : slots)
	{
		const auto &value = registers.floats[reg];
		record.insert(record.end(), value.begin(), value.end());
	}
	return true;
}

std::optional<RetailMeshRecipe> RetailMeshRecipe::Build(const RecipeStage &vertexStage, const RecipeStage &pixelStage,
	const RetailShader::FixedState &fixed, const MeshEffectParams &shared)
{
	auto vertex = Stage::Build(vertexStage, {}, shared);
	auto pixel = Stage::Build(pixelStage, fixed, shared);
	if (!vertex || !pixel)
		return std::nullopt;
	return RetailMeshRecipe{std::move(*vertex), std::move(*pixel)};
}

bool RetailMeshRecipe::Pack(const MeshEffectParams &member, std::span<std::vector<float>, 2> records) const
{
	return vertex.Pack(member, records[0]) && pixel.Pack(member, records[1]);
}
}
