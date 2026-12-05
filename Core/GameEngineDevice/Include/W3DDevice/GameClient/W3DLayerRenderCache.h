#pragma once

#include "WW3D2/RenderPipelineCache.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace RetailShader
{
struct FixedVertexKey;
struct FixedPixelKey;
struct Interface;
struct Translation;
}

class W3DLayerRenderCache
{
public:
	struct FixedShader
	{
		Render::ShaderId id;
		const RetailShader::Interface *layout = nullptr;
		explicit operator bool() const { return bool(id); }
	};

	explicit W3DLayerRenderCache(Render::Device &device);
	~W3DLayerRenderCache();
	W3DLayerRenderCache(const W3DLayerRenderCache &) = delete;
	W3DLayerRenderCache &operator=(const W3DLayerRenderCache &) = delete;

	Render::PipelineId Pipeline(const Render::PipelineDesc &desc, std::string *error) const;
	Render::VertexLayoutId Layout(const Render::VertexLayoutDesc &desc) const;
	Render::VertexLayoutId Fvf_Layout(std::uint32_t fvf) const;
	Render::ShaderId Shader(const Render::ShaderDesc &desc, std::string *error) const;
	Render::ShaderId Shader(Render::ShaderStage stage, std::uint64_t sourceHash,
		const RetailShader::Translation &source, const char *label, std::string *error) const;
	FixedShader Fixed_Vertex(const RetailShader::FixedVertexKey &key, std::string &error) const;
	FixedShader Fixed_Pixel(const RetailShader::FixedPixelKey &key, std::string &error) const;

private:
	struct FixedPrograms;

	struct ShaderEntry
	{
		Render::ShaderId id;
		Render::ShaderStage stage;
		std::string entryPoint;
		std::vector<std::uint32_t> spirv;
		std::uint32_t floatRegisters;
		std::uint32_t intRegisters;
		std::uint32_t boolRegisters;
		std::uint32_t textureSlotMask;
	};

	Render::Device &Device;
	mutable Render::PipelineCache Pipelines;
	mutable std::vector<std::pair<Render::VertexLayoutDesc, Render::VertexLayoutId>> Layouts;
	mutable std::map<std::uint32_t, Render::VertexLayoutId> FvfLayouts;
	mutable std::multimap<std::uint64_t, ShaderEntry> Shaders;
	std::unique_ptr<FixedPrograms> Fixed;
};
