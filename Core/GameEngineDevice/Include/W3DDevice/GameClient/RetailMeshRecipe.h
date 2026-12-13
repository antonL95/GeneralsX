#pragma once

#include "WW3D2/retailfxprogram.h"
#include "RetailShader/FixedDraw.h"
#include "RetailShader/PackRegisters.h"

#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace RetailFX
{
struct RecipeStage
{
	const Program &program;
	const ParamPlan &plan;
	const RetailShader::UniformLayout &layout;
	std::span<const unsigned> slots;
};

inline bool packStageFull(const RecipeStage &stage, const RetailShader::FixedState &fixed,
	const MeshEffectParams &params, Registers &scratch, std::vector<std::uint8_t> &uniforms,
	std::vector<float> *instanceValues, bool zeroInstanceSlots,
	const Registers *compareWith = nullptr, bool *equal = nullptr)
{
	const ClearedRegisters clear(scratch, stage.plan.registerExtent);
	if (!fillRegisters(stage.program, stage.plan, params, scratch))
		return false;
	if (compareWith && equal)
		*equal = scratch.floats == compareWith->floats && scratch.booleans == compareWith->booleans;
	RetailShader::packRegistersInto(stage.layout, reinterpret_cast<const float (*)[4]>(scratch.floats.data()),
		scratch.booleans.data(), fixed, uniforms);
	if (instanceValues)
		RetailShader::gatherRegisterSlots(stage.slots, reinterpret_cast<const float (*)[4]>(scratch.floats.data()),
			*instanceValues, zeroInstanceSlots ? &uniforms : nullptr);
	return true;
}

class RetailMeshRecipe
{
public:
	bool Rebuild(const RecipeStage &vertex, const RecipeStage &pixel,
		const RetailShader::FixedState &fixed, const MeshEffectParams &shared);
	bool Update_Shared(const RecipeStage &vertex, const RecipeStage &pixel,
		const RetailShader::FixedState &fixed, const MeshEffectParams &shared);
	static std::optional<RetailMeshRecipe> Build(const RecipeStage &vertex, const RecipeStage &pixel,
		const RetailShader::FixedState &fixed, const MeshEffectParams &shared);
	bool Pack(const MeshEffectParams &member, std::span<std::vector<float>, 2> records) const;
	std::span<const std::uint8_t> Vertex_Uniforms() const { return vertex.uniforms; }
	std::span<const std::uint8_t> Pixel_Uniforms() const { return pixel.uniforms; }
	unsigned Member_Instructions() const { return vertex.program.Member_Instructions() + pixel.program.Member_Instructions(); }

private:
	struct Stage
	{
		RegisterRecipe program;
		std::vector<unsigned> slots;
		std::vector<std::uint8_t> uniforms;

		bool Rebuild(const RecipeStage &stage, const RetailShader::FixedState &fixed,
			const MeshEffectParams &shared);
		bool Update_Shared(const RecipeStage &stage, const RetailShader::FixedState &fixed,
			const MeshEffectParams &shared);
		bool Pack(const MeshEffectParams &member, std::vector<float> &record) const;
	};
	Stage vertex, pixel;
};
class FixedMeshRecipe
{
public:
	FixedMeshRecipe() = default;
	FixedMeshRecipe(const RetailShader::FixedDrawState &state, const RetailShader::UniformLayout &vertexLayout,
		const RetailShader::UniformLayout &pixelLayout, std::span<const unsigned> slots);
	void Rebuild(const RetailShader::FixedDrawState &state, const RetailShader::UniformLayout &vertexLayout,
		const RetailShader::UniformLayout &pixelLayout, std::span<const unsigned> slots);
	void Update_Projection(const float projection[4][4]);
	std::size_t Record_Size() const { return memberSlots.size() * 4; }
	void Pack(const RetailShader::FixedDrawState &member, std::span<float> record) const;
	void Pack(const RetailShader::FixedDrawState &member, std::vector<float> &record) const;
	std::span<const std::uint8_t> Vertex_Uniforms() const { return vertexUniforms; }
	std::span<const std::uint8_t> Pixel_Uniforms() const { return pixelUniforms; }

private:
	std::vector<unsigned> memberSlots;
	std::vector<std::uint8_t> vertexUniforms, pixelUniforms;
};

}
