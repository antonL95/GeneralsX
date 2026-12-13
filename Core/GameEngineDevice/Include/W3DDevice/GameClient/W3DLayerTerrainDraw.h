#pragma once

#include "WW3D2/RenderDevice.h"
#include "WW3D2/RenderTextureConvert.h"
#include "WW3D2/retailfx.h"
#include "WW3D2/retailfxprogram.h"
#include "RetailShader/EffectState.h"
#include "RetailShader/FixedDraw.h"

#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

class W3DLayerRenderCache;

namespace RetailShadowLayer
{
enum class DecalBlend : std::uint8_t;
}

struct W3DLayerTerrainCounts
{
	std::uint64_t atlasSampleDraws = 0;
	std::uint64_t terrainDepthDraws = 0;
	std::uint64_t terrainBaseDraws = 0;
	std::uint64_t terrainBlendDraws = 0;
	std::uint64_t terrainThirdDraws = 0;
	std::uint64_t terrainShadowDraws = 0;
	std::uint64_t vegetationDraws = 0;
	std::uint64_t shroudDraws = 0;
	std::uint64_t shoreDraws = 0;
	std::uint64_t roadDraws = 0;
	std::uint64_t blend3Draws = 0;
	std::uint64_t scorchDraws = 0;
	std::uint64_t trackDraws = 0;
	std::array<std::uint64_t, 3> projectedDecalDraws{};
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

struct W3DLayerTerrainVertex
{
	float position[3] = {};
	float normal[3] = {};
	std::uint32_t diffuse = 0;
	float uv[2] = {};
	std::uint32_t fill = 0;
};

struct W3DLayerVegetationVertex
{
	float position[3] = {};
	float normal[3] = {};
	float uv[2] = {};
	float sway[2] = {};
	std::uint32_t color = 0;
};

struct W3DLayerVegetationCall
{
	std::span<const W3DLayerVegetationVertex> vertices;
	std::span<const std::uint16_t> indices;
	std::uint32_t indexCount = 0;
	int batch = -1;
	std::uint64_t geometryRevision = 0;
	std::uint32_t dirtyVertexBegin = 0;
	std::uint32_t dirtyVertexEnd = 0;
	RetailFX::SetBinding setBinding;
	std::function<Render::TextureId(std::string_view)> getTexture;
	std::array<std::uint32_t, 8> samplerMaxAnisotropy{};
};

struct W3DLayerTerrainBlockDraw
{
	Render::BufferId baseVertices;
	std::uint32_t baseIndexCount = 0;
	Render::BufferId blendVertices;
	std::uint32_t blendIndexCount = 0;
};

struct W3DLayerRetailTerrainCall
{
	bool shadowPass = false;
	Render::BufferId quadIndices;
	std::span<const W3DLayerTerrainBlockDraw> blocks;
	std::span<const W3DLayerTerrainVertex> thirdVertices;
	std::span<const std::uint32_t> thirdIndices;
	Render::TextureId thirdAtlas;
	RetailFX::SetBinding setBinding;
	std::function<Render::TextureId(std::string_view)> getTexture;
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

struct W3DLayerTerrainDepthCall
{
	std::uint32_t fvf = 0x212u;
	Render::BufferId vertexBuffer;
	std::uint32_t vertexOffset = 0;
	Render::BufferId indexBuffer;
	std::uint32_t indexOffset = 0;
	std::uint32_t indexCount = 0;
	std::uint32_t firstIndex = 0;
	std::int32_t baseVertex = 0;
	float world[4][4] = {};
	float view[4][4] = {};
	float projection[4][4] = {};
	Render::CullMode cull = Render::CullMode::None;
};

struct W3DLayerTerrainShadowCall
{
	std::span<const Render::BufferId> tiles;
	Render::BufferId indices;
	Render::TextureId texture;
	std::uint32_t indexCount = 0;
	Render::CullMode cull = Render::CullMode::None;
	RetailShader::Constants vertexConstants;
	RetailShader::Constants pixelConstants;
};

struct W3DLayerTerrainShroudCall
{
	std::uint32_t fvf = 0x212u;
	Render::BufferId vertexBuffer;
	std::uint32_t vertexOffset = 0;
	Render::BufferId indexBuffer;
	std::uint32_t indexOffset = 0;
	std::uint32_t indexCount = 0;
	std::uint32_t firstIndex = 0;
	std::int32_t baseVertex = 0;
	float world[4][4] = {};
	float view[4][4] = {};
	float projection[4][4] = {};
	float shroudProjection[4][4] = {};
	Render::TextureId shroudTexture;
	bool filterLinear = true;
	bool alphaFogOfWar = false;
	Render::CullMode cull = Render::CullMode::None;
};

struct W3DLayerTerrainShoreCall
{
	std::uint32_t fvf = 0x252u;
	Render::BufferId vertexBuffer;
	std::uint32_t vertexOffset = 0;
	Render::BufferId indexBuffer;
	std::uint32_t indexOffset = 0;
	std::uint32_t indexCount = 0;
	std::uint32_t firstIndex = 0;
	std::int32_t baseVertex = 0;
	float world[4][4] = {};
	float view[4][4] = {};
	float projection[4][4] = {};
	Render::TextureId destAlphaLut;
	Render::CullMode cull = Render::CullMode::None;
};

struct W3DLayerTerrainRoadCall
{
	std::uint32_t fvf = 0x142u;
	Render::BufferId vertexBuffer;
	std::uint32_t vertexOffset = 0;
	Render::BufferId indexBuffer;
	std::uint32_t indexOffset = 0;
	std::uint32_t indexCount = 0;
	std::uint32_t firstIndex = 0;
	std::int32_t baseVertex = 0;
	float world[4][4] = {};
	float view[4][4] = {};
	float projection[4][4] = {};
	Render::TextureId baseTexture;
	Render::TextureId noise1Texture;
	float noise1Matrix[4][4] = {};
	Render::TextureId noise2Texture;
	float noise2Matrix[4][4] = {};
	bool isBlend3 = false;
	bool clampBase = false;
	Render::CullMode cull = Render::CullMode::None;
};

struct W3DLayerTerrainDecalCall
{
	std::uint32_t fvf = 0x142u;
	Render::BufferId vertexBuffer;
	std::uint32_t vertexOffset = 0;
	Render::BufferId indexBuffer;
	std::uint32_t indexOffset = 0;
	std::uint32_t indexCount = 0;
	std::uint32_t firstIndex = 0;
	std::int32_t baseVertex = 0;
	float world[4][4] = {};
	float view[4][4] = {};
	float projection[4][4] = {};
	Render::TextureId texture;
	Render::SamplerDesc sampler;
	bool isTrack = false;
	Render::CullMode cull = Render::CullMode::None;
};

struct W3DLayerTerrainViewportInput
{
	float minX = 0.0f;
	float minY = 0.0f;
	float maxX = 1.0f;
	float maxY = 1.0f;
	int targetWidth = 0;
	int targetHeight = 0;
	float minDepth = 0.0f;
	float maxDepth = 1.0f;
};

struct W3DLayerShroudProjectionInput
{
	float cellWidth = 0.0f;
	float cellHeight = 0.0f;
	float drawOriginX = 0.0f;
	float drawOriginY = 0.0f;
	int textureWidth = 0;
	int textureHeight = 0;
	bool hasMap = false;
};

struct W3DLayerNoise2ProjectionInput
{
	bool macroStretched = false;
	bool hasRetailEnvironment = false;
	int xExtent = 0;
	int yExtent = 0;
	int borderSize = 0;
	float mapXYFactor = 10.0f;
};

bool Compute_Terrain_Viewport(const W3DLayerTerrainViewportInput &input,
	Render::Viewport &viewport, Render::ScissorRect &scissor);

void Transpose_D3D_Projection(const float (&d3dProjectionColMajor)[4][4], float zNear, float zFar,
	int zBias, float (&outRowMajor)[4][4]);

void Compute_D3D_Projection_From_WW(const float (&wwProjectionColMajor)[4][4], float zNear, float zFar,
	bool perspective, int zBias, float (&outRowMajor)[4][4]);

bool Compute_Shroud_Projection_Matrix(const float (&inverseView)[4][4],
	const W3DLayerShroudProjectionInput &input, float (&outMatrix)[4][4]);

void Compute_Noise1_Projection_Matrix(const float (&inverseView)[4][4],
	const std::array<float, 4> &cloudUV, float (&outMatrix)[4][4]);

void Compute_Noise2_Projection_Matrix(const float (&inverseView)[4][4],
	const W3DLayerNoise2ProjectionInput &input, float (&outMatrix)[4][4]);

void Box_Filter_A1R5G5B5_Mip(const std::uint16_t *source, std::uint32_t sourceWidth, std::uint32_t sourceHeight,
	std::uint16_t *destination);

W3DLayerTerrainAtlas Create_Terrain_Atlas(Render::Device &device, std::uint32_t width, std::uint32_t height,
	std::uint32_t levels, const std::uint16_t *level0, bool usePacked16, std::string *error = nullptr);

bool Upload_Shroud_Dirty_Rect(Render::Device &device, Render::TextureId shroudTexture,
	Render::LegacyFormat sourceFormat, std::uint32_t textureWidth, std::uint32_t textureHeight,
	const Render::TextureRegion &dirtyRect, const void *fullCpuBuffer, std::uint32_t fullRowPitch,
	std::string *error = nullptr);

class W3DLayerTerrainDraw
{
public:
	W3DLayerTerrainDraw(Render::Device &device, const W3DLayerRenderCache &cache);
	~W3DLayerTerrainDraw();
	W3DLayerTerrainDraw(const W3DLayerTerrainDraw &) = delete;
	W3DLayerTerrainDraw &operator=(const W3DLayerTerrainDraw &) = delete;

	void Begin(const Render::TargetFormats &formats, const Render::Viewport &viewport, const Render::ScissorRect &scissor);
	void Set_Viewport(const Render::Viewport &viewport, const Render::ScissorRect &scissor);
	void End();

	bool Configure_Terrain_Effect(const RetailFX::Effect &effect, std::string *error = nullptr);
	bool Terrain_Effect_Ready(bool shadowPass = false) const;
	bool Draw_Retail_Terrain(const W3DLayerRetailTerrainCall &call, std::string *error = nullptr);

	bool Configure_Vegetation_Effect(const RetailFX::Effect &effect, std::string *error = nullptr);
	bool Vegetation_Effect_Ready() const { return Vegetation.ready; }
	bool Vegetation_Batch_Current(int batch, std::uint64_t revision, std::uint32_t vertexBytes,
		std::uint32_t indexBytes) const;
	bool Draw_Retail_Vegetation(const W3DLayerVegetationCall &call, std::string *error = nullptr);

	bool Draw_Fixed(const W3DLayerFixedTerrainCall &call, std::string *error = nullptr);
	bool Draw_Depth_Prepass(const W3DLayerTerrainDepthCall &call, std::string *error = nullptr);
	bool Draw_Shadow_Receiver(const W3DLayerTerrainShadowCall &call, std::string *error = nullptr);
	bool Draw_Shroud_Pass(const W3DLayerTerrainShroudCall &call, std::string *error = nullptr);
	bool Draw_Shore_Pass(const W3DLayerTerrainShoreCall &call, std::string *error = nullptr);
	bool Draw_Road_Or_Blend3_Pass(const W3DLayerTerrainRoadCall &call, std::string *error = nullptr);
	bool Draw_Scorch_Or_Track_Pass(const W3DLayerTerrainDecalCall &call, std::string *error = nullptr);
	bool Draw_Projected_Decal(const W3DLayerTerrainDecalCall &call, RetailShadowLayer::DecalBlend blend,
		std::string *error = nullptr);
	void Prewarm_Decals(const Render::TargetFormats &formats);
	bool Draw_Atlas_Sample(Render::TextureId atlas, const Render::SamplerDesc &samplerDesc, float minU, float minV,
		float maxU, float maxV, std::string *error = nullptr);

	const W3DLayerTerrainCounts &Counts() const { return FrameCounts; }
	void Reset_Counts() { FrameCounts = {}; }

private:
	bool Draw_Decal_Pass(const W3DLayerTerrainDecalCall &call, const Render::PipelineDesc &pipeline,
		const Render::SamplerDesc &sampler, bool modulateAlpha, std::string *error);

	struct EffectSampler
	{
		std::uint32_t slot = 0;
		std::string texture;
		Render::SamplerId sampler;
		RetailShader::SamplerState samplerState;
		bool whiteFallback = false;
	};

	struct TerrainVariant
	{
		Render::ShaderId vertexShader;
		Render::ShaderId pixelShader;
		Render::VertexLayoutId vertexLayout;
		RetailFX::Program vertexProgram;
		RetailFX::Program pixelProgram;
		RetailShader::Interface vertexInterface;
		RetailShader::Interface pixelInterface;
		RetailShader::PassState passState;
		std::vector<EffectSampler> samplers;
		bool ready = false;
	};

	void Ensure_White_Texture();
	bool Build_Terrain_Variant(const RetailFX::Effect &effect, const RetailFX::Pass &pass, bool shadowVariant,
		TerrainVariant &out, std::string *error);
	bool Build_Vegetation_Variant(const RetailFX::Effect &effect, const RetailFX::Pass &pass, TerrainVariant &out,
		std::string *error);
	Render::UniformBinding Pack_Constants(const RetailShader::Interface &shaderInterface,
		const RetailShader::Constants &constants);

	Render::Device &Layer;
	const W3DLayerRenderCache &Cache;
	Render::TargetFormats Targets;
	Render::Viewport CurrentViewport;
	Render::ScissorRect CurrentScissor;
	Render::TextureId WhiteTexture;
	Render::ShaderId ShadowReceivePixel;
	RetailShader::Interface ShadowReceivePixelInterface;
	struct VegetationBatchBuffer
	{
		Render::BufferId vertices;
		Render::BufferId indices;
		std::uint32_t vertexCapacity = 0;
		std::uint32_t indexCapacity = 0;
		std::uint64_t revision = 0;
	};

	TerrainVariant PlainTerrain;
	TerrainVariant ShadowTerrain;
	TerrainVariant Vegetation;
	std::array<VegetationBatchBuffer, 8> VegetationBatches;
	W3DLayerTerrainCounts FrameCounts;
	bool Active = false;
};
