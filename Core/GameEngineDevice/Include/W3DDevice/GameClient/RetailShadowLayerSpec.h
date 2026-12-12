#pragma once

#include "RetailShader/FixedFunction.h"
#include "WW3D2/RenderDevice.h"
#include "WW3D2/RenderVertexElements.h"

#include <cstdint>
#include <vector>

namespace RetailShadowLayer
{

constexpr std::uint32_t ShadowCasterFvf = Render::Fvf::XyzRhw | (2u << Render::Fvf::TexCountShift);
constexpr std::uint32_t TerrainShadowReceiveFvf =
	Render::Fvf::Xyz | Render::Fvf::Diffuse | (2u << Render::Fvf::TexCountShift);
constexpr std::uint32_t TerrainScorchFvf =
	Render::Fvf::Xyz | Render::Fvf::Diffuse | (1u << Render::Fvf::TexCountShift);
constexpr std::uint32_t DecalFvf =
	Render::Fvf::Xyz | Render::Fvf::Diffuse | (1u << Render::Fvf::TexCountShift);
constexpr std::uint32_t TreeShadowFvf =
	Render::Fvf::Xyz | Render::Fvf::Normal | Render::Fvf::Diffuse | (2u << Render::Fvf::TexCountShift);
constexpr std::uint32_t ShadowVolumeFvf = Render::Fvf::Xyz;
constexpr std::uint32_t ScreenQuadFvf = Render::Fvf::XyzRhw | Render::Fvf::Diffuse;

constexpr std::uint8_t ShadowCasterCutoutAlphaRef = 96;
constexpr std::uint8_t ShadowVolumeStencilRef = 0x80;
constexpr std::uint8_t ShadowVolumeFillStencilRef = 0x01;
constexpr std::uint8_t OccludedClearStencilRef = 0x80;
constexpr std::uint32_t OccludedSingleBitMask = 0x80808080u;

enum class TerrainShadowMapMode : std::uint8_t
{
	Opaque,
	Cutout
};

struct ShadowInstance
{
	std::uint32_t palette = 0;
	std::uint32_t skinned = 0;
	float world[12]{};
};

struct ShadowProjection
{
	float rows[3][4]{};
	float texel[4]{};
};

static_assert(sizeof(ShadowInstance) == 56 && sizeof(ShadowProjection) == 64);

enum class DecalBlend : std::uint8_t
{
	Multiplicative,
	Alpha,
	Additive
};

enum class VolumePass : std::uint8_t
{
	FrontIncrement,
	BackDecrement
};

enum class OccludedQuadMode : std::uint8_t
{
	PlayerTint,
	StencilClear
};

struct ScreenQuadVertex
{
	float x = 0.0f;
	float y = 0.0f;
	float z = 0.0f;
	float rhw = 1.0f;
	std::uint32_t color = 0;
};

static_assert(sizeof(ScreenQuadVertex) == 20);

bool Shadow_Caster_Layout(Render::VertexLayoutDesc &layout);
Render::VertexLayoutDesc Static_Shadow_Caster_Layout(bool skinned, bool cutout);
bool Terrain_Shadow_Receive_Layout(Render::VertexLayoutDesc &layout);
bool Terrain_Scorch_Layout(Render::VertexLayoutDesc &layout);
bool Decal_Layout(Render::VertexLayoutDesc &layout);
bool Tree_Shadow_Layout(Render::VertexLayoutDesc &layout);
bool Shadow_Volume_Layout(Render::VertexLayoutDesc &layout);
bool Screen_Quad_Layout(Render::VertexLayoutDesc &layout);

RetailShader::FixedVertexKey Shadow_Caster_Vertex_Key();
std::uint64_t Shadow_Caster_Pixel_Hash(TerrainShadowMapMode mode);
RetailShader::FixedVertexKey Terrain_Shadow_Receive_Vertex_Key();
RetailShader::FixedVertexKey Terrain_Scorch_Vertex_Key();
RetailShader::FixedPixelKey Terrain_Scorch_Pixel_Key();
RetailShader::FixedVertexKey Decal_Vertex_Key();
RetailShader::FixedPixelKey Decal_Pixel_Key();
RetailShader::FixedVertexKey Tree_Shadow_Vertex_Key();
RetailShader::FixedPixelKey Tree_Shadow_Pixel_Key();
RetailShader::FixedVertexKey Shadow_Volume_Vertex_Key();
RetailShader::FixedVertexKey Screen_Quad_Vertex_Key();
RetailShader::FixedPixelKey Diffuse_Only_Pixel_Key();

Render::PipelineDesc Shadow_Caster_Pipeline(const Render::TargetFormats &targets, TerrainShadowMapMode mode);
Render::PipelineDesc Terrain_Shadow_Receive_Pipeline(const Render::TargetFormats &targets);
Render::PipelineDesc Terrain_Scorch_Pipeline(const Render::TargetFormats &targets);
Render::PipelineDesc Decal_Pipeline(const Render::TargetFormats &targets, DecalBlend blend);
Render::PipelineDesc Tree_Shadow_Pipeline(const Render::TargetFormats &targets);
Render::PipelineDesc Shadow_Volume_Pipeline(
	const Render::TargetFormats &targets, VolumePass pass, std::uint32_t stencilShadowMask);
Render::PipelineDesc Shadow_Volume_Fill_Pipeline(
	const Render::TargetFormats &targets, std::uint32_t stencilShadowMask);
Render::PipelineDesc Occluded_Stencil_Pipeline(
	const Render::TargetFormats &targets, OccludedQuadMode mode, std::uint32_t stencilShadowMask);

Render::SamplerDesc Shadow_Caster_Cutout_Sampler();
Render::SamplerDesc Terrain_Shadow_Receive_Sampler();
Render::SamplerDesc Terrain_Scorch_Sampler(bool bilinear, bool trilinear);

void Fill_Shadow_Caster_Constants(
	bool floatDepth, bool cutout, float (&c0)[4], Render::FixedStageUniforms &fixed);
void Fill_Terrain_Shadow_Receive_Constants(
	float viewDistance, float fillRed, float fillGreen, float fillBlue, int mapSize,
	float (&c0)[4], float (&c1)[4], float (&c2)[4]);
void Fill_Terrain_Shadow_Stage_Matrices(
	const float (&inverseView)[4][4], const float (&worldToShadow)[4][4], int mapSize,
	float (&stageMatrices)[4][4][4]);
void Fill_Screen_Viewport_Register(float x, float y, float width, float height, float (&viewport)[4]);
void Build_Screen_Quad(
	int x, int y, int width, int height, std::uint32_t color, ScreenQuadVertex (&vertices)[4]);

RetailShader::Constants Build_Shadow_Caster_Vertex_Constants(float width, float height);
RetailShader::Constants Build_Shadow_Caster_Pixel_Constants(bool floatDepth, bool cutout);
std::vector<std::uint8_t> Pack_Shadow_Caster_Pixel_Constants(const RetailShader::Translation &source,
	bool floatDepth, bool cutout);
RetailShader::Constants Build_Screen_Quad_Vertex_Constants(float x, float y, float width, float height);
RetailShader::Constants Build_World_View_Proj_Vertex_Constants(
	const float (&world)[4][4], const float (&view)[4][4], const float (&projection)[4][4]);
RetailShader::Constants Build_Terrain_Shadow_Receive_Vertex_Constants(
	const float (&world)[4][4], const float (&view)[4][4], const float (&projection)[4][4],
	const float (&inverseView)[4][4], const float (&worldToShadow)[4][4], int mapSize);
RetailShader::Constants Build_Terrain_Shadow_Receive_Pixel_Constants(
	float viewDistance, float fillRed, float fillGreen, float fillBlue, int mapSize);

}
