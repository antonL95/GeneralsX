#pragma once

#include "WW3D2/RenderPipelineCache.h"

#include <filesystem>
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
struct CacheEntry;
class ShaderLibrary;
}

struct W3DPipelineListLoad
{
	bool found = false;
	std::size_t loaded = 0;
	Render::RecipeWarmResult warm;
	std::string error;
	double ms = 0.0;
};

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
	Render::ShaderId Shader(Render::ShaderStage stage, std::uint64_t sourceHash, const RetailShader::CacheEntry &entry,
		const char *label, std::string *error) const;
	const std::vector<Render::PipelineRecipe> &Recipes() const { return Pipelines.Recipes(); }
	const Render::PipelineCacheStats &Pipeline_Stats() const { return Pipelines.Stats(); }
	Render::RecipeWarmResult Warm_Recipes(const RetailShader::ShaderLibrary &library,
		const std::vector<Render::PipelineRecipe> &recipes, std::vector<std::string> *errors) const;
	W3DPipelineListLoad Load_List(const std::filesystem::path &path, const RetailShader::ShaderLibrary &library) const;
	bool Save_List(const std::filesystem::path &path, std::size_t &saved, std::string &error) const;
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
