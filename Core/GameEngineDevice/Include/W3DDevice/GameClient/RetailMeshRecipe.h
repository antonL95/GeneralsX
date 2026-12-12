#pragma once

#include "WW3D2/retailfxprogram.h"
#include "RetailShader/Translator.h"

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

		static std::optional<Stage> Build(const RecipeStage &stage, const RetailShader::FixedState &fixed,
			const MeshEffectParams &shared);
		bool Pack(const MeshEffectParams &member, std::vector<float> &record) const;
	};
	RetailMeshRecipe(Stage vertexStage, Stage pixelStage)
		: vertex(std::move(vertexStage)), pixel(std::move(pixelStage)) {}
	Stage vertex, pixel;
};
}
