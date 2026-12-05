#pragma once

#include "WW3D2/RenderDevice.h"
#include "WW3D2/RenderPipelineCache.h"
#include "RetailShader/FixedDraw.h"

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <utility>

struct W3DLayerTerrainCounts
{
	std::uint64_t atlasSampleDraws = 0;
	std::uint64_t terrainDepthDraws = 0;
	std::uint64_t terrainBaseDraws = 0;
	std::uint64_t terrainBlendDraws = 0;
	std::uint64_t terrainThirdDraws = 0;
	std::uint64_t vegetationDraws = 0;
	std::uint64_t shroudDraws = 0;
	std::uint64_t shoreDraws = 0;
	std::uint64_t roadDraws = 0;
	std::uint64_t blend3Draws = 0;
	std::uint64_t scorchDraws = 0;
	std::uint64_t trackDraws = 0;
};

struct W3DLayerTerrainAtlas
{
	Render::TextureId texture;
	Render::PixelFormat format = Render::PixelFormat::BGRA8;
	std::uint32_t width = 0;
	std::uint32_t height = 0;
	std::uint32_t levels = 0;
	std::uint64_t totalBytes = 0;
};

struct W3DLayerFixedTerrainCall
{
	std::uint32_t fvf = 0;
	Render::BufferId vertexBuffer;
	std::uint32_t vertexOffset = 0;
	Render::BufferId indexBuffer;
	std::uint32_t indexOffset = 0;
	Render::IndexFormat indexFormat = Render::IndexFormat::UInt16;
	std::uint32_t indexCount = 0;
	std::uint32_t firstIndex = 0;
	std::int32_t baseVertex = 0;
	RetailShader::FixedDrawState fixed;
	std::array<Render::TextureBinding, RetailShader::fixedStageCount> textures{};
	Render::ColorTargetBlend blend;
	Render::DepthStencilState depthStencil;
	Render::RasterState raster;
	Render::Topology topology = Render::Topology::TriangleList;
	const char *label = "terrain fixed";
};

void Box_Filter_A1R5G5B5_Mip(const std::uint16_t *source, std::uint32_t sourceWidth, std::uint32_t sourceHeight,
	std::uint16_t *destination);

W3DLayerTerrainAtlas Create_Terrain_Atlas(Render::Device &device, std::uint32_t width, std::uint32_t height,
	std::uint32_t levels, const std::uint16_t *level0, bool usePacked16, std::string *error = nullptr);

class W3DLayerTerrainDraw
{
public:
	explicit W3DLayerTerrainDraw(Render::Device &device);
	~W3DLayerTerrainDraw();
	W3DLayerTerrainDraw(const W3DLayerTerrainDraw &) = delete;
	W3DLayerTerrainDraw &operator=(const W3DLayerTerrainDraw &) = delete;

	void Begin(const Render::TargetFormats &formats, const Render::Viewport &viewport, const Render::ScissorRect &scissor);
	void End();

	bool Draw_Fixed(const W3DLayerFixedTerrainCall &call, std::string *error = nullptr);
	bool Draw_Atlas_Sample(Render::TextureId atlas, const Render::SamplerDesc &samplerDesc, float minU, float minV,
		float maxU, float maxV, std::string *error = nullptr);

	const W3DLayerTerrainCounts &Counts() const { return FrameCounts; }
	void Reset_Counts() { FrameCounts = {}; }

private:
	struct CachedShader
	{
		Render::ShaderId id;
		RetailShader::Interface interface;
	};

	const CachedShader *Fixed_Shader(Render::ShaderStage stage, const RetailShader::FixedDrawState &fixed,
		std::string *error);
	Render::VertexLayoutId Fvf_Layout(std::uint32_t fvf);
	Render::UniformBinding Pack_Constants(const RetailShader::Interface &interface,
		const RetailShader::Constants &constants);

	Render::Device &Layer;
	Render::PipelineCache Pipelines;
	Render::TargetFormats Targets;
	Render::Viewport CurrentViewport;
	Render::ScissorRect CurrentScissor;
	std::map<std::uint32_t, Render::VertexLayoutId> FvfLayouts;
	std::map<std::pair<Render::ShaderStage, std::uint64_t>, CachedShader> FixedShaders;
	W3DLayerTerrainCounts FrameCounts;
	bool Active = false;
};
