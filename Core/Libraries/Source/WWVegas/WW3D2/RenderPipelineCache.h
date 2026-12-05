#pragma once

#include "RenderDevice.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace Render
{

using PipelineKey = std::array<std::uint32_t, 64>;
using ShaderStamp = std::array<std::uint64_t, 4>;

constexpr std::size_t PipelineRecipeLimit = 4096;

PipelineKey Pipeline_Key(const PipelineDesc &desc);
PipelineDesc Pipeline_From_Key(const PipelineKey &key);
bool Same_Vertex_Layout(const VertexLayoutDesc &a, const VertexLayoutDesc &b);

struct PipelineRecipe
{
	ShaderStamp vertexShader{};
	ShaderStamp pixelShader{};
	bool hasPixelShader = false;
	bool hasVertexLayout = false;
	VertexLayoutDesc vertexLayout;
	PipelineKey state{};
};

struct RecipeWarmResult
{
	std::size_t created = 0;
	std::size_t present = 0;
	std::size_t unresolved = 0;
	std::size_t failed = 0;
};

struct PipelineCacheStats
{
	std::size_t created = 0;
	std::size_t hits = 0;
	std::size_t failures = 0;
	std::size_t refused = 0;
	std::size_t warmed = 0;
	std::size_t unrecorded = 0;
};

class PipelineCache
{
public:
	using CreateFunction = std::function<PipelineId(const PipelineDesc &, std::string *)>;
	using ShaderResolver = std::function<ShaderId(const ShaderStamp &)>;
	using LayoutResolver = std::function<VertexLayoutId(const VertexLayoutDesc &)>;

	explicit PipelineCache(CreateFunction create);

	PipelineId Get(const PipelineDesc &desc, std::string *error);
	std::size_t Warm(const std::vector<PipelineDesc> &descs, std::vector<std::string> *errors);
	bool Contains(const PipelineDesc &desc) const;
	std::size_t Size() const { return Pipelines.size(); }
	const PipelineCacheStats &Stats() const { return Counts; }

	void Name_Shader(ShaderId id, const ShaderStamp &stamp);
	void Name_Layout(VertexLayoutId id, const VertexLayoutDesc &layout);
	const std::vector<PipelineRecipe> &Recipes() const { return Recorded; }
	RecipeWarmResult Warm_Recipes(const std::vector<PipelineRecipe> &recipes, const ShaderResolver &shader,
		const LayoutResolver &layout, std::vector<std::string> *errors);

private:
	void Record(const PipelineDesc &desc);

	CreateFunction Create;
	std::map<std::uint32_t, ShaderStamp> ShaderNames;
	std::map<std::uint32_t, VertexLayoutDesc> LayoutNames;
	std::vector<PipelineRecipe> Recorded;
	std::map<PipelineKey, PipelineId> Pipelines;
	std::map<PipelineKey, std::string> Failed;
	PipelineCacheStats Counts;
};

}
