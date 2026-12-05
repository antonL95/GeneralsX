#include "RenderPipelineCache.h"

#include <tuple>
#include <utility>

namespace Render
{
namespace
{

static_assert(sizeof(PipelineDesc) == 96, "a PipelineDesc field changed: update Visit_Pipeline and its tests");
static_assert(sizeof(ColorTargetBlend) == 8);
static_assert(sizeof(DepthStencilState) == 14);
static_assert(sizeof(RasterState) == 12);
static_assert(sizeof(TargetFormats) == 16);
static_assert(MaxColorTargets == 4);

constexpr std::size_t Pipeline_Key_Fields()
{
	return 4 + MaxColorTargets * 8 + 1 + 4 + 2 * 4 + 2 + 6 + MaxColorTargets + 3;
}

static_assert(Pipeline_Key_Fields() == std::tuple_size<PipelineKey>::value);

template <typename Key, typename Desc>
void Visit_Pipeline(Key &key, Desc &desc)
{
	key.Field(desc.vertexShader.value);
	key.Field(desc.pixelShader.value);
	key.Field(desc.vertexLayout.value);
	key.Field(desc.topology);
	for (auto &blend : desc.blend)
	{
		key.Field(blend.enabled);
		key.Field(blend.sourceColor);
		key.Field(blend.destinationColor);
		key.Field(blend.colorOperation);
		key.Field(blend.sourceAlpha);
		key.Field(blend.destinationAlpha);
		key.Field(blend.alphaOperation);
		key.Field(blend.writeMask);
	}
	key.Field(desc.alphaToCoverage);
	auto &depth = desc.depthStencil;
	key.Field(depth.depthTest);
	key.Field(depth.depthWrite);
	key.Field(depth.depthCompare);
	key.Field(depth.stencilTest);
	for (auto *face : {&depth.front, &depth.back})
	{
		key.Field(face->compare);
		key.Field(face->fail);
		key.Field(face->depthFail);
		key.Field(face->pass);
	}
	key.Field(depth.stencilReadMask);
	key.Field(depth.stencilWriteMask);
	auto &raster = desc.raster;
	key.Field(raster.cull);
	key.Field(raster.frontFace);
	key.Field(raster.fill);
	key.Field(raster.depthBias);
	key.Field(raster.depthClip);
	key.Field(raster.clipPlaneMask);
	for (auto &format : desc.targets.color)
		key.Field(format);
	key.Field(desc.targets.colorCount);
	key.Field(desc.targets.depth);
	key.Field(desc.targets.samples);
}

class KeyWriter
{
public:
	template <typename T>
	void Field(const T &value)
	{
		Key[Next++] = static_cast<std::uint32_t>(value);
	}

	PipelineKey Key{};

private:
	std::size_t Next = 0;
};

class KeyReader
{
public:
	explicit KeyReader(const PipelineKey &key) : Key(key) {}

	template <typename T>
	void Field(T &value)
	{
		value = static_cast<T>(Key[Next++]);
	}

	void Field(bool &value) { value = Key[Next++] != 0; }

private:
	const PipelineKey &Key;
	std::size_t Next = 0;
};

}

PipelineKey Pipeline_Key(const PipelineDesc &desc)
{
	KeyWriter key;
	Visit_Pipeline(key, desc);
	return key.Key;
}

PipelineDesc Pipeline_From_Key(const PipelineKey &key)
{
	PipelineDesc desc;
	KeyReader reader(key);
	Visit_Pipeline(reader, desc);
	return desc;
}

bool Same_Vertex_Layout(const VertexLayoutDesc &a, const VertexLayoutDesc &b)
{
	if (a.attributeCount != b.attributeCount || a.streamCount != b.streamCount)
		return false;
	for (std::uint32_t i = 0; i < MaxVertexAttributes; ++i)
	{
		const VertexAttribute &left = a.attributes[i];
		const VertexAttribute &right = b.attributes[i];
		if (left.location != right.location || left.stream != right.stream || left.offset != right.offset ||
			left.format != right.format)
			return false;
	}
	for (std::uint32_t i = 0; i < MaxVertexStreams; ++i)
		if (a.streams[i].stride != b.streams[i].stride || a.streams[i].rate != b.streams[i].rate)
			return false;
	return true;
}

PipelineCache::PipelineCache(CreateFunction create) : Create(std::move(create)) {}

PipelineId PipelineCache::Get(const PipelineDesc &desc, std::string *error)
{
	const PipelineKey key = Pipeline_Key(desc);
	if (const auto found = Pipelines.find(key); found != Pipelines.end())
	{
		++Counts.hits;
		return found->second;
	}
	if (const auto failed = Failed.find(key); failed != Failed.end())
	{
		++Counts.refused;
		if (error)
			*error = failed->second;
		return {};
	}
	std::string reason;
	const PipelineId id = Create(desc, &reason);
	if (!id)
	{
		++Counts.failures;
		if (reason.empty())
			reason = "the device created no pipeline";
		if (error)
			*error = reason;
		Failed.emplace(key, std::move(reason));
		return {};
	}
	++Counts.created;
	Pipelines.emplace(key, id);
	Record(desc);
	return id;
}

std::size_t PipelineCache::Warm(const std::vector<PipelineDesc> &descs, std::vector<std::string> *errors)
{
	const std::size_t before = Counts.created;
	for (const PipelineDesc &desc : descs)
	{
		if (Contains(desc))
			continue;
		std::string error;
		if (!Get(desc, &error) && errors)
			errors->push_back(std::move(error));
	}
	const std::size_t created = Counts.created - before;
	Counts.warmed += created;
	return created;
}

bool PipelineCache::Contains(const PipelineDesc &desc) const
{
	return Pipelines.count(Pipeline_Key(desc)) != 0;
}

void PipelineCache::Name_Shader(ShaderId id, const ShaderStamp &stamp)
{
	if (id)
		ShaderNames[id.value] = stamp;
}

void PipelineCache::Name_Layout(VertexLayoutId id, const VertexLayoutDesc &layout)
{
	if (id)
		LayoutNames[id.value] = layout;
}

void PipelineCache::Record(const PipelineDesc &desc)
{
	const auto vertex = ShaderNames.find(desc.vertexShader.value);
	const auto pixel = ShaderNames.find(desc.pixelShader.value);
	const auto layout = LayoutNames.find(desc.vertexLayout.value);
	if (Recorded.size() >= PipelineRecipeLimit || vertex == ShaderNames.end() ||
		(desc.pixelShader && pixel == ShaderNames.end()) || (desc.vertexLayout && layout == LayoutNames.end()))
	{
		++Counts.unrecorded;
		return;
	}
	PipelineRecipe recipe;
	recipe.vertexShader = vertex->second;
	recipe.hasPixelShader = static_cast<bool>(desc.pixelShader);
	if (recipe.hasPixelShader)
		recipe.pixelShader = pixel->second;
	recipe.hasVertexLayout = static_cast<bool>(desc.vertexLayout);
	if (recipe.hasVertexLayout)
		recipe.vertexLayout = layout->second;
	PipelineDesc state = desc;
	state.vertexShader = {};
	state.pixelShader = {};
	state.vertexLayout = {};
	recipe.state = Pipeline_Key(state);
	Recorded.push_back(recipe);
}

RecipeWarmResult PipelineCache::Warm_Recipes(const std::vector<PipelineRecipe> &recipes, const ShaderResolver &shader,
	const LayoutResolver &layout, std::vector<std::string> *errors)
{
	RecipeWarmResult result;
	for (const PipelineRecipe &recipe : recipes)
	{
		PipelineDesc desc = Pipeline_From_Key(recipe.state);
		desc.vertexShader = shader(recipe.vertexShader);
		if (recipe.hasPixelShader)
			desc.pixelShader = shader(recipe.pixelShader);
		if (recipe.hasVertexLayout)
			desc.vertexLayout = layout(recipe.vertexLayout);
		if (!desc.vertexShader || (recipe.hasPixelShader && !desc.pixelShader) ||
			(recipe.hasVertexLayout && !desc.vertexLayout))
		{
			++result.unresolved;
			continue;
		}
		Name_Shader(desc.vertexShader, recipe.vertexShader);
		if (recipe.hasPixelShader)
			Name_Shader(desc.pixelShader, recipe.pixelShader);
		if (recipe.hasVertexLayout)
			Name_Layout(desc.vertexLayout, recipe.vertexLayout);
		if (Contains(desc))
		{
			++result.present;
			continue;
		}
		std::string error;
		if (Get(desc, &error))
			++result.created;
		else
		{
			++result.failed;
			if (errors)
				errors->push_back(std::move(error));
		}
	}
	Counts.warmed += result.created;
	return result;
}

}
