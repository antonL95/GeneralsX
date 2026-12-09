#include "W3DDevice/GameClient/W3DLayerRenderCache.h"

#include "RetailShader/Cache.h"
#include "RetailShader/FixedFunction.h"
#include "RetailShader/ShaderLibrary.h"
#include "WW3D2/RenderEffectLayouts.h"
#include "WW3D2/RenderPipelineList.h"

#include <algorithm>
#include <chrono>
#include <string_view>
#include <utility>

struct W3DLayerRenderCache::FixedPrograms
{
	struct Program
	{
		Render::ShaderId id;
		RetailShader::Interface layout;

		FixedShader Reference() const { return {id, &layout}; }
	};

	std::map<RetailShader::FixedVertexKey, Program> vertices;
	std::map<RetailShader::FixedPixelKey, Program> pixels;
};

W3DLayerRenderCache::W3DLayerRenderCache(Render::Device &device)
	: Device(device),
	  Pipelines([&device](const Render::PipelineDesc &desc, std::string *error) { return device.Create_Pipeline(desc, error); }),
	  Fixed(std::make_unique<FixedPrograms>())
{
}

W3DLayerRenderCache::~W3DLayerRenderCache()
{
	for (const auto &shader : Shaders)
		Device.Release_Shader(shader.second.id);
}

Render::PipelineId W3DLayerRenderCache::Pipeline(const Render::PipelineDesc &desc, std::string *error) const
{
	return Pipelines.Get(desc, error);
}

Render::VertexLayoutId W3DLayerRenderCache::Layout(const Render::VertexLayoutDesc &desc) const
{
	for (const auto &layout : Layouts)
		if (Render::Same_Vertex_Layout(layout.first, desc))
			return layout.second;

	const auto id = Device.Create_Vertex_Layout(desc);
	if (id)
	{
		Layouts.emplace_back(desc, id);
		Pipelines.Name_Layout(id, desc);
	}
	return id;
}

Render::VertexLayoutId W3DLayerRenderCache::Fvf_Layout(std::uint32_t fvf) const
{
	auto [found, inserted] = FvfLayouts.try_emplace(fvf);
	if (inserted)
	{
		Render::VertexLayoutDesc desc;
		if (Render::Layout_From_Fvf(fvf, desc))
			found->second = Layout(desc);
	}
	return found->second;
}

Render::ShaderId W3DLayerRenderCache::Shader(const Render::ShaderDesc &desc, std::string *error) const
{
	if (!desc.spirv || desc.spirvWords == 0)
	{
		if (error)
			*error = "shader has no SPIR-V";
		return {};
	}

	const std::string_view entry = desc.entryPoint ? desc.entryPoint : "main";
	const auto [first, last] = Shaders.equal_range(desc.sourceHash);
	for (auto it = first; it != last; ++it)
	{
		const auto &shader = it->second;
		if (shader.stage == desc.stage && shader.entryPoint == entry && shader.floatRegisters == desc.floatRegisters &&
			shader.intRegisters == desc.intRegisters && shader.boolRegisters == desc.boolRegisters &&
			shader.textureSlotMask == desc.textureSlotMask && shader.spirv.size() == desc.spirvWords &&
			std::equal(shader.spirv.begin(), shader.spirv.end(), desc.spirv))
			return shader.id;
	}

	const auto id = Device.Create_Shader(desc, error);
	if (id)
		Shaders.emplace(desc.sourceHash, ShaderEntry{id, desc.stage, std::string(entry),
			{desc.spirv, desc.spirv + desc.spirvWords}, desc.floatRegisters, desc.intRegisters,
			desc.boolRegisters, desc.textureSlotMask});
	return id;
}

Render::ShaderId W3DLayerRenderCache::Shader(Render::ShaderStage stage, std::uint64_t sourceHash,
	const RetailShader::Translation &source, const char *label, std::string *error) const
{
	const auto layout = RetailShader::uniformLayout(source.shaderInterface);
	Render::ShaderDesc desc;
	desc.stage = stage;
	desc.spirv = source.spirv.data();
	desc.spirvWords = source.spirv.size();
	desc.entryPoint = source.entry.c_str();
	desc.floatRegisters = layout.floatRegisters;
	desc.intRegisters = layout.intRegisters;
	desc.boolRegisters = layout.boolRegisters;
	desc.textureSlotMask = RetailShader::textureSlotMask(source.shaderInterface);
	desc.sourceHash = sourceHash;
	desc.label = label;
	return Shader(desc, error);
}

namespace
{
Render::ShaderStamp Stamp_Of(const RetailShader::CacheKey &key)
{
	return {key.bytecode, key.check, key.tokens, key.options};
}

RetailShader::CacheKey Key_Of(const Render::ShaderStamp &stamp)
{
	RetailShader::CacheKey key;
	key.bytecode = stamp[0];
	key.check = stamp[1];
	key.tokens = static_cast<std::uint32_t>(stamp[2]);
	key.options = stamp[3];
	return key;
}
}

Render::ShaderId W3DLayerRenderCache::Shader(Render::ShaderStage stage, std::uint64_t sourceHash,
	const RetailShader::CacheEntry &entry, const char *label, std::string *error) const
{
	const auto id = Shader(stage, sourceHash, entry.translation, label, error);
	if (id)
		Pipelines.Name_Shader(id, Stamp_Of(entry.key));
	return id;
}

Render::RecipeWarmResult W3DLayerRenderCache::Warm_Recipes(const RetailShader::ShaderLibrary &library,
	const std::vector<Render::PipelineRecipe> &recipes, std::vector<std::string> *errors) const
{
	const auto resolveShader = [&](const Render::ShaderStamp &stamp) -> Render::ShaderId {
		const RetailShader::CacheKey key = Key_Of(stamp);
		const RetailShader::CacheEntry *entry = library.entryForKey(key);
		if (!entry)
			return {};
		const auto stage = entry->translation.shaderInterface.pixel ? Render::ShaderStage::Pixel : Render::ShaderStage::Vertex;
		std::string error;
		return Shader(stage, key.bytecode, *entry, "warm", &error);
	};
	const auto resolveLayout = [this](const Render::VertexLayoutDesc &desc) { return Layout(desc); };
	return Pipelines.Warm_Recipes(recipes, resolveShader, resolveLayout, errors);
}

W3DPipelineListLoad W3DLayerRenderCache::Load_List(const std::filesystem::path &path,
	const RetailShader::ShaderLibrary &library) const
{
	W3DPipelineListLoad result;
	const auto started = std::chrono::steady_clock::now();
	std::error_code code;
	result.found = std::filesystem::exists(path, code);
	if (result.found)
	{
		const auto recipes = Render::Load_Pipeline_List(path, RetailShader::translatorVersion, result.error);
		if (recipes)
		{
			result.loaded = recipes->size();
			std::vector<std::string> errors;
			result.warm = Warm_Recipes(library, *recipes, &errors);
			if (!errors.empty())
				result.error = errors.front();
		}
	}
	result.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
	return result;
}

bool W3DLayerRenderCache::Save_List(const std::filesystem::path &path, std::size_t &saved, std::string &error) const
{
	saved = Pipelines.Recipes().size();
	return Render::Save_Pipeline_List(path, Pipelines.Recipes(), RetailShader::translatorVersion, error);
}

W3DLayerRenderCache::FixedShader W3DLayerRenderCache::Fixed_Vertex(
	const RetailShader::FixedVertexKey &key, std::string &error) const
{
	if (const auto found = Fixed->vertices.find(key); found != Fixed->vertices.end())
		return found->second.Reference();
	RetailShader::Options options;
	options.spirvWriter = RetailShader::SpirvWriter::Own;
	auto source = RetailShader::fixedVertexShader(key, error, options);
	if (!source)
		return {};
	const auto id = Shader(Render::ShaderStage::Vertex, RetailShader::fixedKeyHash(key), *source, "fixed vertex", &error);
	if (!id)
		return {};
	return Fixed->vertices.emplace(key, FixedPrograms::Program{id, std::move(source->shaderInterface)}).first->second.Reference();
}

W3DLayerRenderCache::FixedShader W3DLayerRenderCache::Fixed_Pixel(
	const RetailShader::FixedPixelKey &key, std::string &error) const
{
	if (const auto found = Fixed->pixels.find(key); found != Fixed->pixels.end())
		return found->second.Reference();
	RetailShader::Options options;
	options.spirvWriter = RetailShader::SpirvWriter::Own;
	auto source = RetailShader::fixedPixelShader(key, error, options);
	if (!source)
		return {};
	const auto id = Shader(Render::ShaderStage::Pixel, RetailShader::fixedKeyHash(key), *source, "fixed pixel", &error);
	if (!id)
		return {};
	return Fixed->pixels.emplace(key, FixedPrograms::Program{id, std::move(source->shaderInterface)}).first->second.Reference();
}
