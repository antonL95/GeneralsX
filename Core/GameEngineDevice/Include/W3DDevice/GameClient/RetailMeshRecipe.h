#pragma once

#include "WW3D2/retailfxprogram.h"
#include "RetailShader/FixedDraw.h"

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

class RetailMeshRecipe
{
public:
	bool Rebuild(const RecipeStage &vertex, const RecipeStage &pixel,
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
