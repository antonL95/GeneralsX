#include "W3DDevice/GameClient/W3DLayerRenderCache.h"

#include "RetailShader/FixedFunction.h"
#include "WW3D2/RenderEffectLayouts.h"

#include <algorithm>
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
		Layouts.emplace_back(desc, id);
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
