#include "W3DDevice/GameClient/RetailShadowLayerSpec.h"

#include "RetailShader/HandWritten.h"
#include "WW3D2/RenderEffectLayouts.h"
#include "WW3D2/RenderSkinGeometry.h"
#include "WW3D2/RenderStaticMeshes.h"

#include <cstddef>
#include <cstring>

namespace RetailShadowLayer
{
namespace
{

constexpr std::uint8_t ColorWriteRgb = Render::ColorWriteRed | Render::ColorWriteGreen | Render::ColorWriteBlue;
constexpr float D3dCompareGreater = 5.0f;

Render::PipelineDesc Base_Pipeline(const Render::TargetFormats &targets)
{
	Render::PipelineDesc desc;
	desc.targets = targets;
	desc.topology = Render::Topology::TriangleList;
	desc.raster.frontFace = Render::FrontFace::Clockwise;
	desc.raster.cull = Render::CullMode::Front;
	desc.depthStencil.depthTest = true;
	desc.depthStencil.depthWrite = false;
	desc.depthStencil.depthCompare = Render::CompareFunction::LessEqual;
	desc.blend[0].writeMask = ColorWriteRgb;
	return desc;
}

void Multiply_Matrices(const float (&left)[4][4], const float (&right)[4][4], float (&result)[4][4])
{
	for (int row = 0; row < 4; ++row)
	{
		for (int col = 0; col < 4; ++col)
		{
			float sum = 0.0f;
			for (int k = 0; k < 4; ++k)
				sum += left[row][k] * right[k][col];
			result[row][col] = sum;
		}
	}
}

}

bool Shadow_Caster_Layout(Render::VertexLayoutDesc &layout)
{
	return Render::Layout_From_Fvf(ShadowCasterFvf, layout);
}

Render::VertexLayoutDesc Static_Shadow_Caster_Layout(bool skinned, bool cutout)
{
	Render::VertexLayoutDesc layout;
	layout.streams[0].stride = sizeof(Render::StaticMeshVertex);
	layout.streamCount = 1;
	layout.attributes[layout.attributeCount++] = {0, 0, offsetof(Render::StaticMeshVertex, position),
		Render::AttributeFormat::Float3};
	if (cutout)
		layout.attributes[layout.attributeCount++] = {1, 0, offsetof(Render::StaticMeshVertex, uv),
			Render::AttributeFormat::Float2};
	if (skinned)
	{
		layout.streams[1].stride = sizeof(Render::SkinVertex);
		layout.streamCount = 2;
		layout.attributes[layout.attributeCount++] = {10, 1, offsetof(Render::SkinVertex, position1), Render::AttributeFormat::Float3};
		layout.attributes[layout.attributeCount++] = {14, 1, offsetof(Render::SkinVertex, bones), Render::AttributeFormat::Float2};
		layout.attributes[layout.attributeCount++] = {15, 1, offsetof(Render::SkinVertex, weights), Render::AttributeFormat::Float2};
	}
	return layout;
}

bool Terrain_Shadow_Receive_Layout(Render::VertexLayoutDesc &layout)
{
	return Render::Layout_From_Fvf(TerrainShadowReceiveFvf, layout);
}

bool Terrain_Scorch_Layout(Render::VertexLayoutDesc &layout)
{
	return Render::Layout_From_Fvf(TerrainScorchFvf, layout);
}

bool Decal_Layout(Render::VertexLayoutDesc &layout)
{
	return Render::Layout_From_Fvf(DecalFvf, layout);
}

bool Tree_Shadow_Layout(Render::VertexLayoutDesc &layout)
{
	return Render::Layout_From_Fvf(TreeShadowFvf, layout);
}

bool Shadow_Volume_Layout(Render::VertexLayoutDesc &layout)
{
	return Render::Layout_From_Fvf(ShadowVolumeFvf, layout);
}

bool Screen_Quad_Layout(Render::VertexLayoutDesc &layout)
{
	return Render::Layout_From_Fvf(ScreenQuadFvf, layout);
}

RetailShader::FixedVertexKey Shadow_Caster_Vertex_Key()
{
	RetailShader::FixedVertexKey key;
	key.position = RetailShader::PositionKind::Screen;
	key.texcoordSizes[0] = 2;
	key.texcoordSizes[1] = 2;
	key.stages[0].source = RetailShader::TexcoordSource::Vertex;
	key.stages[0].index = 0;
	key.stages[1].source = RetailShader::TexcoordSource::Vertex;
	key.stages[1].index = 1;
	return key;
}

std::uint64_t Shadow_Caster_Pixel_Hash(TerrainShadowMapMode mode)
{
	return mode == TerrainShadowMapMode::Cutout ? RetailShader::terrainShadowCutoutDepthHash : RetailShader::terrainShadowDepthHash;
}

RetailShader::FixedVertexKey Terrain_Shadow_Receive_Vertex_Key()
{
	RetailShader::FixedVertexKey key;
	key.position = RetailShader::PositionKind::Object;
	key.diffuse = true;
	key.texcoordSizes[0] = 2;
	key.texcoordSizes[1] = 2;
	for (unsigned stage = 0; stage < 4; ++stage)
	{
		key.stages[stage].source = RetailShader::TexcoordSource::CameraPosition;
		key.stages[stage].index = 0;
		key.stages[stage].transformCount = 3;
	}
	return key;
}

RetailShader::FixedVertexKey Terrain_Scorch_Vertex_Key()
{
	RetailShader::FixedVertexKey key;
	key.position = RetailShader::PositionKind::Object;
	key.diffuse = true;
	key.texcoordSizes[0] = 2;
	key.stages[0].source = RetailShader::TexcoordSource::Vertex;
	key.stages[0].index = 0;
	return key;
}

RetailShader::FixedPixelKey Terrain_Scorch_Pixel_Key()
{
	RetailShader::FixedPixelKey key;
	auto &stage0 = key.stages[0];
	stage0.colorOperation = RetailShader::StageOperation::Modulate;
	stage0.colorArguments = {
		RetailShader::StageArgument::Current,
		RetailShader::StageArgument::Texture,
		RetailShader::StageArgument::Diffuse
	};
	stage0.alphaOperation = RetailShader::StageOperation::SelectArg1;
	stage0.alphaArguments = {
		RetailShader::StageArgument::Current,
		RetailShader::StageArgument::Texture,
		RetailShader::StageArgument::Diffuse
	};
	return key;
}

RetailShader::FixedVertexKey Decal_Vertex_Key()
{
	return Terrain_Scorch_Vertex_Key();
}

RetailShader::FixedPixelKey Decal_Pixel_Key()
{
	RetailShader::FixedPixelKey key = Terrain_Scorch_Pixel_Key();
	key.stages[0].alphaOperation = RetailShader::StageOperation::Modulate;
	return key;
}

RetailShader::FixedVertexKey Tree_Shadow_Vertex_Key()
{
	RetailShader::FixedVertexKey key;
	key.position = RetailShader::PositionKind::Object;
	key.normal = true;
	key.diffuse = true;
	key.texcoordSizes[0] = 2;
	key.texcoordSizes[1] = 2;
	key.stages[0].source = RetailShader::TexcoordSource::Vertex;
	key.stages[0].index = 0;
	return key;
}

RetailShader::FixedPixelKey Tree_Shadow_Pixel_Key()
{
	return Decal_Pixel_Key();
}

RetailShader::FixedVertexKey Shadow_Volume_Vertex_Key()
{
	RetailShader::FixedVertexKey key;
	key.position = RetailShader::PositionKind::Object;
	return key;
}

RetailShader::FixedVertexKey Screen_Quad_Vertex_Key()
{
	RetailShader::FixedVertexKey key;
	key.position = RetailShader::PositionKind::Screen;
	key.diffuse = true;
	return key;
}

RetailShader::FixedPixelKey Diffuse_Only_Pixel_Key()
{
	return {};
}

Render::PipelineDesc Shadow_Caster_Pipeline(const Render::TargetFormats &targets, TerrainShadowMapMode mode)
{
	Render::PipelineDesc desc = Base_Pipeline(targets);
	desc.raster.cull = Render::CullMode::None;
	desc.depthStencil.depthWrite = true;
	desc.blend[0].enabled = false;
	desc.blend[0].writeMask = Render::ColorWriteAll;
	desc.label = mode == TerrainShadowMapMode::Cutout ? "terrain-shadow-map-cutout" : "terrain-shadow-map-opaque";
	return desc;
}

Render::PipelineDesc Terrain_Shadow_Receive_Pipeline(const Render::TargetFormats &targets)
{
	Render::PipelineDesc desc = Base_Pipeline(targets);
	desc.depthStencil.depthCompare = Render::CompareFunction::Equal;
	desc.blend[0].enabled = true;
	desc.blend[0].sourceColor = Render::BlendFactor::DestinationColor;
	desc.blend[0].destinationColor = Render::BlendFactor::Zero;
	desc.blend[0].sourceAlpha = Render::BlendFactor::DestinationColor;
	desc.blend[0].destinationAlpha = Render::BlendFactor::Zero;
	desc.label = "terrain-shadow";
	return desc;
}

Render::PipelineDesc Terrain_Scorch_Pipeline(const Render::TargetFormats &targets)
{
	Render::PipelineDesc desc = Base_Pipeline(targets);
	desc.blend[0].enabled = true;
	desc.blend[0].sourceColor = Render::BlendFactor::SourceAlpha;
	desc.blend[0].destinationColor = Render::BlendFactor::InverseSourceAlpha;
	desc.blend[0].sourceAlpha = Render::BlendFactor::SourceAlpha;
	desc.blend[0].destinationAlpha = Render::BlendFactor::InverseSourceAlpha;
	desc.label = "terrain-scorch";
	return desc;
}

Render::PipelineDesc Decal_Pipeline(const Render::TargetFormats &targets, DecalBlend blend)
{
	Render::PipelineDesc desc = Base_Pipeline(targets);
	desc.blend[0].enabled = true;
	switch (blend)
	{
	case DecalBlend::Multiplicative:
		desc.blend[0].sourceColor = Render::BlendFactor::Zero;
		desc.blend[0].destinationColor = Render::BlendFactor::SourceColor;
		desc.blend[0].sourceAlpha = Render::BlendFactor::Zero;
		desc.blend[0].destinationAlpha = Render::BlendFactor::SourceColor;
		desc.label = "shadow-decal-multiplicative";
		break;
	case DecalBlend::Alpha:
		desc.blend[0].sourceColor = Render::BlendFactor::SourceAlpha;
		desc.blend[0].destinationColor = Render::BlendFactor::InverseSourceAlpha;
		desc.blend[0].sourceAlpha = Render::BlendFactor::SourceAlpha;
		desc.blend[0].destinationAlpha = Render::BlendFactor::InverseSourceAlpha;
		desc.label = "terrain-decal-alpha";
		break;
	case DecalBlend::Additive:
		desc.blend[0].sourceColor = Render::BlendFactor::One;
		desc.blend[0].destinationColor = Render::BlendFactor::One;
		desc.blend[0].sourceAlpha = Render::BlendFactor::One;
		desc.blend[0].destinationAlpha = Render::BlendFactor::One;
		desc.label = "terrain-decal-additive";
		break;
	}
	return desc;
}

Render::PipelineDesc Tree_Shadow_Pipeline(const Render::TargetFormats &targets)
{
	Render::PipelineDesc desc = Base_Pipeline(targets);
	desc.raster.cull = Render::CullMode::None;
	desc.blend[0].enabled = true;
	desc.blend[0].sourceColor = Render::BlendFactor::SourceAlpha;
	desc.blend[0].destinationColor = Render::BlendFactor::InverseSourceAlpha;
	desc.blend[0].sourceAlpha = Render::BlendFactor::SourceAlpha;
	desc.blend[0].destinationAlpha = Render::BlendFactor::InverseSourceAlpha;
	desc.label = "terrain-tree-shadows";
	return desc;
}

Render::PipelineDesc Shadow_Volume_Pipeline(
	const Render::TargetFormats &targets, VolumePass pass, std::uint32_t stencilShadowMask)
{
	Render::PipelineDesc desc = Base_Pipeline(targets);
	desc.raster.cull = pass == VolumePass::FrontIncrement ? Render::CullMode::Front : Render::CullMode::Back;
	desc.blend[0].enabled = false;
	desc.blend[0].writeMask = 0;
	desc.depthStencil.stencilTest = true;
	desc.depthStencil.stencilReadMask = static_cast<std::uint8_t>(stencilShadowMask & 0xffu);
	desc.depthStencil.stencilWriteMask = 0xffu;

	Render::StencilFace face;
	face.compare = stencilShadowMask == OccludedSingleBitMask
		? Render::CompareFunction::NotEqual
		: Render::CompareFunction::GreaterEqual;
	face.fail = Render::StencilOperation::Keep;
	face.depthFail = Render::StencilOperation::Keep;
	face.pass = pass == VolumePass::FrontIncrement
		? Render::StencilOperation::IncrementWrap
		: Render::StencilOperation::DecrementClamp;
	desc.depthStencil.front = face;
	desc.depthStencil.back = face;
	desc.label = pass == VolumePass::FrontIncrement ? "shadow-volume-increment" : "shadow-volume-decrement";
	return desc;
}

Render::PipelineDesc Shadow_Volume_Fill_Pipeline(
	const Render::TargetFormats &targets, std::uint32_t stencilShadowMask)
{
	Render::PipelineDesc desc = Base_Pipeline(targets);
	desc.topology = Render::Topology::TriangleStrip;
	desc.depthStencil.depthCompare = Render::CompareFunction::Always;
	desc.blend[0].enabled = true;
	desc.blend[0].sourceColor = Render::BlendFactor::DestinationColor;
	desc.blend[0].destinationColor = Render::BlendFactor::Zero;
	desc.blend[0].sourceAlpha = Render::BlendFactor::DestinationColor;
	desc.blend[0].destinationAlpha = Render::BlendFactor::Zero;
	desc.depthStencil.stencilTest = true;
	desc.depthStencil.stencilReadMask = static_cast<std::uint8_t>((~stencilShadowMask) & 0xffu);
	desc.depthStencil.stencilWriteMask = 0xffu;

	Render::StencilFace face;
	face.compare = Render::CompareFunction::LessEqual;
	face.fail = Render::StencilOperation::Keep;
	face.depthFail = Render::StencilOperation::Keep;
	face.pass = Render::StencilOperation::Keep;
	desc.depthStencil.front = face;
	desc.depthStencil.back = face;
	desc.label = "shadow-volume-fill";
	return desc;
}

Render::PipelineDesc Occluded_Stencil_Pipeline(
	const Render::TargetFormats &targets, OccludedQuadMode mode, std::uint32_t stencilShadowMask)
{
	Render::PipelineDesc desc = Base_Pipeline(targets);
	desc.topology = Render::Topology::TriangleStrip;
	desc.depthStencil.stencilTest = true;
	desc.depthStencil.stencilWriteMask = 0xffu;

	Render::StencilFace face;
	if (mode == OccludedQuadMode::StencilClear)
	{
		desc.depthStencil.depthCompare = Render::CompareFunction::Never;
		desc.blend[0].enabled = false;
		desc.blend[0].writeMask = 0;
		desc.depthStencil.stencilReadMask = static_cast<std::uint8_t>(stencilShadowMask & 0xffu);
		face.compare = Render::CompareFunction::Less;
		face.fail = Render::StencilOperation::Zero;
		face.depthFail = Render::StencilOperation::Replace;
		face.pass = Render::StencilOperation::Replace;
		desc.label = "occluded-stencil-clear";
	}
	else
	{
		desc.depthStencil.depthCompare = Render::CompareFunction::Always;
		desc.blend[0].enabled = true;
		desc.blend[0].sourceColor = Render::BlendFactor::SourceAlpha;
		desc.blend[0].destinationColor = Render::BlendFactor::InverseSourceAlpha;
		desc.blend[0].sourceAlpha = Render::BlendFactor::SourceAlpha;
		desc.blend[0].destinationAlpha = Render::BlendFactor::InverseSourceAlpha;
		desc.depthStencil.stencilReadMask = 0xffu;
		face.compare = Render::CompareFunction::Equal;
		face.fail = Render::StencilOperation::Keep;
		face.depthFail = Render::StencilOperation::Keep;
		face.pass = Render::StencilOperation::Keep;
		desc.label = "occluded-stencil-tint";
	}
	desc.depthStencil.front = face;
	desc.depthStencil.back = face;
	return desc;
}

Render::SamplerDesc Shadow_Caster_Cutout_Sampler()
{
	Render::SamplerDesc desc;
	desc.addressU = Render::AddressMode::Wrap;
	desc.addressV = Render::AddressMode::Wrap;
	desc.minFilter = Render::Filter::Linear;
	desc.magFilter = Render::Filter::Linear;
	desc.mipFilter = Render::MipFilter::None;
	return desc;
}

Render::SamplerDesc Terrain_Shadow_Receive_Sampler()
{
	Render::SamplerDesc desc;
	desc.addressU = Render::AddressMode::Clamp;
	desc.addressV = Render::AddressMode::Clamp;
	desc.minFilter = Render::Filter::Nearest;
	desc.magFilter = Render::Filter::Nearest;
	desc.mipFilter = Render::MipFilter::None;
	return desc;
}

Render::SamplerDesc Terrain_Scorch_Sampler(bool bilinear, bool trilinear)
{
	Render::SamplerDesc desc;
	desc.addressU = Render::AddressMode::Clamp;
	desc.addressV = Render::AddressMode::Clamp;
	const Render::Filter filter = (bilinear || trilinear) ? Render::Filter::Linear : Render::Filter::Nearest;
	desc.minFilter = filter;
	desc.magFilter = filter;
	desc.mipFilter = trilinear ? Render::MipFilter::Linear : Render::MipFilter::Nearest;
	return desc;
}

void Fill_Shadow_Caster_Constants(
	bool floatDepth, bool cutout, float (&c0)[4], Render::FixedStageUniforms &fixed)
{
	c0[0] = 1.0f;
	c0[1] = 255.0f / 256.0f;
	c0[2] = floatDepth ? 0.0f : -1.0f / 255.0f;
	c0[3] = 0.0f;

	std::memset(&fixed, 0, sizeof(fixed));
	fixed.alphaTest[0] = cutout ? 1.0f : 0.0f;
	fixed.alphaTest[1] = static_cast<float>(ShadowCasterCutoutAlphaRef);
	fixed.alphaTest[2] = D3dCompareGreater;
	fixed.alphaTest[3] = 0.0f;
}

void Fill_Terrain_Shadow_Receive_Constants(
	float viewDistance, float fillRed, float fillGreen, float fillBlue, int mapSize,
	float (&c0)[4], float (&c1)[4], float (&c2)[4])
{
	c0[0] = 1.0f / 255.0f;
	c0[1] = viewDistance > 0.0f ? 1.5f / viewDistance : 0.0f;
	c0[2] = 1.0f;
	c0[3] = 0.0f;

	c1[0] = fillRed - 1.0f;
	c1[1] = fillGreen - 1.0f;
	c1[2] = fillBlue - 1.0f;
	c1[3] = 1.0f;

	c2[0] = static_cast<float>(mapSize);
	c2[1] = 0.0f;
	c2[2] = 0.0f;
	c2[3] = 0.0f;
}

void Fill_Terrain_Shadow_Stage_Matrices(
	const float (&inverseView)[4][4], const float (&worldToShadow)[4][4], int mapSize,
	float (&stageMatrices)[4][4][4])
{
	const float offset = mapSize > 0 ? 0.5f / static_cast<float>(mapSize) : 0.0f;
	for (int stage = 0; stage < 4; ++stage)
	{
		float shifted[4][4];
		std::memcpy(shifted, worldToShadow, sizeof(shifted));
		shifted[3][0] += (stage & 1) ? offset : -offset;
		shifted[3][1] += (stage & 2) ? offset : -offset;
		Multiply_Matrices(inverseView, shifted, stageMatrices[stage]);
	}
}

void Fill_Screen_Viewport_Register(float x, float y, float width, float height, float (&viewport)[4])
{
	viewport[0] = x;
	viewport[1] = y;
	viewport[2] = width != 0.0f ? 2.0f / width : 0.0f;
	viewport[3] = height != 0.0f ? 2.0f / height : 0.0f;
}

void Build_Screen_Quad(
	int x, int y, int width, int height, std::uint32_t color, ScreenQuadVertex (&vertices)[4])
{
	const float left = static_cast<float>(x);
	const float right = static_cast<float>(x + width);
	const float bottom = static_cast<float>(y + height);
	vertices[0] = {right, bottom, 0.0f, 1.0f, color};
	vertices[1] = {right, 0.0f, 0.0f, 1.0f, color};
	vertices[2] = {left, bottom, 0.0f, 1.0f, color};
	vertices[3] = {left, 0.0f, 0.0f, 1.0f, color};
}

RetailShader::Constants Build_Shadow_Caster_Vertex_Constants(float width, float height)
{
	return Build_Screen_Quad_Vertex_Constants(0.0f, 0.0f, width, height);
}

RetailShader::Constants Build_Shadow_Caster_Pixel_Constants(bool floatDepth, bool cutout)
{
	RetailShader::Constants constants;
	Render::FixedStageUniforms fixed{};
	Fill_Shadow_Caster_Constants(floatDepth, cutout, constants.c[0], fixed);
	constants.setAlphaTest(cutout, RetailShader::CompareFunction::Greater, ShadowCasterCutoutAlphaRef);
	return constants;
}

std::vector<std::uint8_t> Pack_Shadow_Caster_Pixel_Constants(const RetailShader::Translation &source,
	bool floatDepth, bool cutout)
{
	return Build_Shadow_Caster_Pixel_Constants(floatDepth, cutout).pack(RetailShader::uniformLayout(source.shaderInterface));
}

RetailShader::Constants Build_Screen_Quad_Vertex_Constants(float x, float y, float width, float height)
{
	RetailShader::Constants constants;
	Fill_Screen_Viewport_Register(x, y, width, height, constants.c[RetailShader::FixedRegister::viewport]);
	return constants;
}

RetailShader::Constants Build_World_View_Proj_Vertex_Constants(
	const float (&world)[4][4], const float (&view)[4][4], const float (&projection)[4][4])
{
	RetailShader::Constants constants;
	float worldView[4][4];
	Multiply_Matrices(world, view, worldView);
	RetailShader::setTransposed(constants, RetailShader::FixedRegister::worldView, worldView);
	RetailShader::setTransposed(constants, RetailShader::FixedRegister::projection, projection);
	return constants;
}

RetailShader::Constants Build_Terrain_Shadow_Receive_Vertex_Constants(
	const float (&world)[4][4], const float (&view)[4][4], const float (&projection)[4][4],
	const float (&inverseView)[4][4], const float (&worldToShadow)[4][4], int mapSize)
{
	RetailShader::Constants constants = Build_World_View_Proj_Vertex_Constants(world, view, projection);
	float stageMatrices[4][4][4];
	Fill_Terrain_Shadow_Stage_Matrices(inverseView, worldToShadow, mapSize, stageMatrices);
	for (std::uint32_t stage = 0; stage < 4; ++stage)
		RetailShader::setTransposed(
			constants, RetailShader::FixedRegister::textureMatrix + stage * 4u, stageMatrices[stage]);
	return constants;
}

RetailShader::Constants Build_Terrain_Shadow_Receive_Pixel_Constants(
	float viewDistance, float fillRed, float fillGreen, float fillBlue, int mapSize)
{
	RetailShader::Constants constants;
	Fill_Terrain_Shadow_Receive_Constants(
		viewDistance, fillRed, fillGreen, fillBlue, mapSize, constants.c[0], constants.c[1], constants.c[2]);
	return constants;
}

}
