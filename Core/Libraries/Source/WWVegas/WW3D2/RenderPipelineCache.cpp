#include "RenderPipelineCache.h"

#include <utility>

namespace Render
{
namespace
{

static_assert(sizeof(PipelineDesc) == 96, "a PipelineDesc field changed: update Pipeline_Key and its tests");
static_assert(sizeof(ColorTargetBlend) == 8);
static_assert(sizeof(DepthStencilState) == 14);
static_assert(sizeof(RasterState) == 12);
static_assert(sizeof(TargetFormats) == 16);
static_assert(MaxColorTargets == 4);

class KeyWriter
{
public:
	template <typename T>
	void Add(T value)
	{
		Key[Next++] = static_cast<std::uint32_t>(value);
	}

	void Add_Face(const StencilFace &face)
	{
		Add(face.compare);
		Add(face.fail);
		Add(face.depthFail);
		Add(face.pass);
	}

	PipelineKey Finish() const { return Key; }

private:
	PipelineKey Key{};
	std::size_t Next = 0;
};

}

PipelineKey Pipeline_Key(const PipelineDesc &desc)
{
	KeyWriter key;
	key.Add(desc.vertexShader.value);
	key.Add(desc.pixelShader.value);
	key.Add(desc.vertexLayout.value);
	key.Add(desc.topology);
	for (const ColorTargetBlend &blend : desc.blend)
	{
		key.Add(blend.enabled);
		key.Add(blend.sourceColor);
		key.Add(blend.destinationColor);
		key.Add(blend.colorOperation);
		key.Add(blend.sourceAlpha);
		key.Add(blend.destinationAlpha);
		key.Add(blend.alphaOperation);
		key.Add(blend.writeMask);
	}
	key.Add(desc.alphaToCoverage);
	const DepthStencilState &depth = desc.depthStencil;
	key.Add(depth.depthTest);
	key.Add(depth.depthWrite);
	key.Add(depth.depthCompare);
	key.Add(depth.stencilTest);
	key.Add_Face(depth.front);
	key.Add_Face(depth.back);
	key.Add(depth.stencilReadMask);
	key.Add(depth.stencilWriteMask);
	const RasterState &raster = desc.raster;
	key.Add(raster.cull);
	key.Add(raster.frontFace);
	key.Add(raster.fill);
	key.Add(raster.depthBias);
	key.Add(raster.depthClip);
	key.Add(raster.clipPlaneMask);
	for (const PixelFormat format : desc.targets.color)
		key.Add(format);
	key.Add(desc.targets.colorCount);
	key.Add(desc.targets.depth);
	key.Add(desc.targets.samples);
	return key.Finish();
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

}
