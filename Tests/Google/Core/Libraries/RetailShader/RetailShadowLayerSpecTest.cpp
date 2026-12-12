#include "W3DDevice/GameClient/RetailShadowLayerSpec.h"

#include "RetailShader/HandWritten.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace
{

using namespace RetailShadowLayer;

TEST(RetailShadowLayerSpec, StaticCasterVerticesHaveGlslAndSpirvTwins)
{
	RetailShader::Options options;
	options.spirvWriter = RetailShader::SpirvWriter::Own;
	for (const bool skinned : {false, true})
		for (const bool cutout : {false, true})
		{
			std::string error;
			const auto vertex = RetailShader::shadowCasterVertex(skinned, cutout, error, options);
			ASSERT_TRUE(vertex) << error;
			EXPECT_EQ(vertex->text.find("#define SKINNED 1") != std::string::npos, skinned);
			EXPECT_EQ(vertex->text.find("#define CUTOUT 1") != std::string::npos, cutout);
			ASSERT_FALSE(vertex->spirv.empty());
			EXPECT_EQ(vertex->spirv.front(), 0x07230203u);
			EXPECT_FALSE(vertex->shaderInterface.pixel);
		}
}

constexpr std::uint32_t DepthShaderTokens[] = {
	0xffff0104,
	0x00000040, 0x80070000, 0xb0e40000,
	0x00000005, 0x83010001, 0x80000000, 0xa0000000,
	0x00000005, 0x83010001, 0x80000001, 0xa0000000,
	0x00000005, 0x82010001, 0x80000001, 0xa0550000,
	0x00000013, 0x80020000, 0x80000001,
	0x00000004, 0x80010000, 0x80550000, 0xa0aa0000, 0x80000000,
	0x00000001, 0x80080000, 0xa0000000,
	0x0000ffff
};

constexpr std::uint32_t CutoutDepthShaderTokens[] = {
	0xffff0104,
	0x00000040, 0x80070000, 0xb0e40000,
	0x00000042, 0x800f0001, 0xb0e40001,
	0x00000005, 0x83010002, 0x80000000, 0xa0000000,
	0x00000005, 0x83010002, 0x80000002, 0xa0000000,
	0x00000005, 0x82010002, 0x80000002, 0xa0550000,
	0x00000013, 0x80020000, 0x80000002,
	0x00000004, 0x80010000, 0x80550000, 0xa0aa0000, 0x80000000,
	0x00000001, 0x80080000, 0x80ff0001,
	0x0000ffff
};

constexpr std::uint32_t ReceiveShaderTokens[] = {
	0xffff0104,
	0x00000040, 0x80070004, 0xb0e40000,
	0x00000042, 0x800f0000, 0xb0e40000,
	0x00000042, 0x800f0001, 0xb0e40001,
	0x00000042, 0x800f0002, 0xb0e40002,
	0x00000042, 0x800f0003, 0xb0e40003,
	0x00000005, 0x80030005, 0x80e40004, 0xa0000002,
	0x00000013, 0x80030005, 0x80e40005,
	0x00000003, 0x80040004, 0x80aa0004, 0xa0550000,
	0x00000004, 0x80010000, 0x80550000, 0xa0000000, 0x80000000,
	0x00000004, 0x80010001, 0x80550001, 0xa0000000, 0x80000001,
	0x00000004, 0x80010002, 0x80550002, 0xa0000000, 0x80000002,
	0x00000004, 0x80010003, 0x80550003, 0xa0000000, 0x80000003,
	0x00000003, 0x80010000, 0x80aa0004, 0x80000000,
	0x00000003, 0x80010001, 0x80aa0004, 0x80000001,
	0x00000003, 0x80010002, 0x80aa0004, 0x80000002,
	0x00000003, 0x80010003, 0x80aa0004, 0x80000003,
	0x0000fffd,
	0x00000058, 0x80010000, 0x80000000, 0xa0aa0000, 0xa0ff0000,
	0x00000058, 0x80010001, 0x80000001, 0xa0aa0000, 0xa0ff0000,
	0x00000058, 0x80010002, 0x80000002, 0xa0aa0000, 0xa0ff0000,
	0x00000058, 0x80010003, 0x80000003, 0xa0aa0000, 0xa0ff0000,
	0x00000012, 0x80010000, 0x80000005, 0x80000001, 0x80000000,
	0x00000012, 0x80010002, 0x80000005, 0x80000003, 0x80000002,
	0x00000012, 0x80010000, 0x80550005, 0x80000002, 0x80000000,
	0x00000004, 0x80070000, 0x80000000, 0xa0e40001, 0xa0ff0001,
	0x0000ffff
};

Render::TargetFormats Scene_Targets()
{
	Render::TargetFormats targets;
	targets.color[0] = Render::PixelFormat::BGRA8;
	targets.colorCount = 1;
	targets.depth = Render::PixelFormat::Depth24Stencil8;
	targets.samples = 1;
	return targets;
}

Render::TargetFormats Shadow_Map_Targets()
{
	Render::TargetFormats targets;
	targets.color[0] = Render::PixelFormat::R32Float;
	targets.colorCount = 1;
	targets.depth = Render::PixelFormat::Depth24Stencil8;
	targets.samples = 1;
	return targets;
}

void Expect_Vertex_Matches_Layout(
	const RetailShader::FixedVertexKey &key, const Render::VertexLayoutDesc &layout)
{
	std::string error;
	const auto translated = RetailShader::fixedVertexShader(key, error);
	ASSERT_TRUE(translated.has_value()) << error;
	EXPECT_FALSE(translated->spirv.empty());
	EXPECT_EQ(translated->shaderInterface.inputs.size(), layout.attributeCount);
	for (const auto &input : translated->shaderInterface.inputs)
	{
		bool found = false;
		for (std::uint32_t i = 0; i < layout.attributeCount; ++i)
		{
			if (layout.attributes[i].location == input.location)
			{
				found = true;
				break;
			}
		}
		EXPECT_TRUE(found) << "missing layout location " << input.location;
	}
}

void Expect_Pixel_Translates(const RetailShader::FixedPixelKey &key, std::size_t expectedTextures)
{
	std::string error;
	const auto translated = RetailShader::fixedPixelShader(key, error);
	ASSERT_TRUE(translated.has_value()) << error;
	EXPECT_FALSE(translated->spirv.empty());
	EXPECT_EQ(translated->shaderInterface.textures.size(), expectedTextures);
}

TEST(RetailShadowLayerSpec, VertexLayoutsMatchCapturedDrawListFvfs)
{
	EXPECT_EQ(ShadowCasterFvf, 516u);
	EXPECT_EQ(TerrainShadowReceiveFvf, 578u);
	EXPECT_EQ(TerrainScorchFvf, 322u);
	EXPECT_EQ(DecalFvf, 322u);
	EXPECT_EQ(TreeShadowFvf, 594u);
	EXPECT_EQ(ShadowVolumeFvf, 2u);
	EXPECT_EQ(ScreenQuadFvf, 68u);

	Render::VertexLayoutDesc layout;
	ASSERT_TRUE(Shadow_Caster_Layout(layout));
	EXPECT_EQ(layout.streamCount, 1u);
	EXPECT_EQ(layout.streams[0].stride, 32u);
	ASSERT_EQ(layout.attributeCount, 3u);
	EXPECT_EQ(layout.attributes[0].location, 0u);
	EXPECT_EQ(layout.attributes[0].format, Render::AttributeFormat::Float4);
	EXPECT_EQ(layout.attributes[0].offset, 0u);
	EXPECT_EQ(layout.attributes[1].location, 4u);
	EXPECT_EQ(layout.attributes[1].format, Render::AttributeFormat::Float2);
	EXPECT_EQ(layout.attributes[1].offset, 16u);
	EXPECT_EQ(layout.attributes[2].location, 5u);
	EXPECT_EQ(layout.attributes[2].format, Render::AttributeFormat::Float2);
	EXPECT_EQ(layout.attributes[2].offset, 24u);

	ASSERT_TRUE(Terrain_Shadow_Receive_Layout(layout));
	EXPECT_EQ(layout.streams[0].stride, 32u);
	ASSERT_EQ(layout.attributeCount, 4u);
	EXPECT_EQ(layout.attributes[0].location, 0u);
	EXPECT_EQ(layout.attributes[1].location, 2u);
	EXPECT_EQ(layout.attributes[1].format, Render::AttributeFormat::ColorBGRA8);
	EXPECT_EQ(layout.attributes[2].location, 4u);
	EXPECT_EQ(layout.attributes[3].location, 5u);

	ASSERT_TRUE(Terrain_Scorch_Layout(layout));
	EXPECT_EQ(layout.streams[0].stride, 24u);
	ASSERT_EQ(layout.attributeCount, 3u);
	EXPECT_EQ(layout.attributes[0].location, 0u);
	EXPECT_EQ(layout.attributes[1].location, 2u);
	EXPECT_EQ(layout.attributes[2].location, 4u);

	ASSERT_TRUE(Decal_Layout(layout));
	EXPECT_EQ(layout.streams[0].stride, 24u);
	EXPECT_EQ(layout.attributeCount, 3u);

	ASSERT_TRUE(Tree_Shadow_Layout(layout));
	EXPECT_EQ(layout.streams[0].stride, 44u);
	ASSERT_EQ(layout.attributeCount, 5u);
	EXPECT_EQ(layout.attributes[0].location, 0u);
	EXPECT_EQ(layout.attributes[1].location, 1u);
	EXPECT_EQ(layout.attributes[2].location, 2u);
	EXPECT_EQ(layout.attributes[3].location, 4u);
	EXPECT_EQ(layout.attributes[4].location, 5u);

	ASSERT_TRUE(Shadow_Volume_Layout(layout));
	EXPECT_EQ(layout.streams[0].stride, 12u);
	ASSERT_EQ(layout.attributeCount, 1u);
	EXPECT_EQ(layout.attributes[0].location, 0u);
	EXPECT_EQ(layout.attributes[0].format, Render::AttributeFormat::Float3);

	ASSERT_TRUE(Screen_Quad_Layout(layout));
	EXPECT_EQ(layout.streams[0].stride, 20u);
	ASSERT_EQ(layout.attributeCount, 2u);
	EXPECT_EQ(layout.attributes[0].location, 0u);
	EXPECT_EQ(layout.attributes[0].format, Render::AttributeFormat::Float4);
	EXPECT_EQ(layout.attributes[1].location, 2u);
	EXPECT_EQ(layout.attributes[1].format, Render::AttributeFormat::ColorBGRA8);
}

TEST(RetailShadowLayerSpec, FixedKeysTranslateAndMatchVertexLayouts)
{
	Render::VertexLayoutDesc layout;

	ASSERT_TRUE(Shadow_Caster_Layout(layout));
	Expect_Vertex_Matches_Layout(Shadow_Caster_Vertex_Key(), layout);

	ASSERT_TRUE(Terrain_Shadow_Receive_Layout(layout));
	Expect_Vertex_Matches_Layout(Terrain_Shadow_Receive_Vertex_Key(), layout);

	ASSERT_TRUE(Terrain_Scorch_Layout(layout));
	Expect_Vertex_Matches_Layout(Terrain_Scorch_Vertex_Key(), layout);
	Expect_Pixel_Translates(Terrain_Scorch_Pixel_Key(), 1);

	ASSERT_TRUE(Decal_Layout(layout));
	Expect_Vertex_Matches_Layout(Decal_Vertex_Key(), layout);
	Expect_Pixel_Translates(Decal_Pixel_Key(), 1);

	ASSERT_TRUE(Tree_Shadow_Layout(layout));
	Expect_Vertex_Matches_Layout(Tree_Shadow_Vertex_Key(), layout);
	Expect_Pixel_Translates(Tree_Shadow_Pixel_Key(), 1);

	ASSERT_TRUE(Shadow_Volume_Layout(layout));
	Expect_Vertex_Matches_Layout(Shadow_Volume_Vertex_Key(), layout);

	ASSERT_TRUE(Screen_Quad_Layout(layout));
	Expect_Vertex_Matches_Layout(Screen_Quad_Vertex_Key(), layout);
	Expect_Pixel_Translates(Diffuse_Only_Pixel_Key(), 0);

	EXPECT_NE(
		RetailShader::fixedKeyHash(Terrain_Scorch_Pixel_Key()),
		RetailShader::fixedKeyHash(Decal_Pixel_Key()));
}

TEST(RetailShadowLayerSpec, HandWrittenTerrainShadowShadersResolveSpirv)
{
	std::string error;
	const auto depth = RetailShader::handWrittenShader(DepthShaderTokens, error);
	ASSERT_TRUE(depth.has_value()) << error;
	EXPECT_TRUE(depth->shaderInterface.textures.empty());
	EXPECT_TRUE(RetailShader::handWrittenSpirv(depth->text).has_value());
	EXPECT_EQ(Shadow_Caster_Pixel_Hash(TerrainShadowMapMode::Opaque), RetailShader::bytecodeHash(DepthShaderTokens));

	const auto cutout = RetailShader::handWrittenShader(CutoutDepthShaderTokens, error);
	ASSERT_TRUE(cutout.has_value()) << error;
	ASSERT_EQ(cutout->shaderInterface.textures.size(), 1u);
	EXPECT_EQ(cutout->shaderInterface.textures[0].slot, 1u);
	EXPECT_TRUE(RetailShader::handWrittenSpirv(cutout->text).has_value());
	EXPECT_EQ(Shadow_Caster_Pixel_Hash(TerrainShadowMapMode::Cutout), RetailShader::bytecodeHash(CutoutDepthShaderTokens));

	RetailShader::Options options;
	options.spirvWriter = RetailShader::SpirvWriter::Own;
	const auto cutoutByHash = RetailShader::handWrittenShader(Shadow_Caster_Pixel_Hash(TerrainShadowMapMode::Cutout),
		error, options);
	ASSERT_TRUE(cutoutByHash.has_value()) << error;
	EXPECT_EQ(cutoutByHash->text, cutout->text);
	EXPECT_FALSE(cutoutByHash->spirv.empty());

	EXPECT_EQ(RetailShader::terrainShadowReceiveHash, RetailShader::bytecodeHash(ReceiveShaderTokens));
	const auto receive = RetailShader::handWrittenShader(RetailShader::terrainShadowReceiveHash, error, options);
	ASSERT_TRUE(receive.has_value()) << error;
	ASSERT_EQ(receive->shaderInterface.textures.size(), 4u);
	for (std::uint32_t slot = 0; slot < 4; ++slot)
		EXPECT_EQ(receive->shaderInterface.textures[slot].slot, slot);
	EXPECT_FALSE(receive->spirv.empty());
}

TEST(RetailShadowLayerSpec, TerrainShadowMapAndReceivePipelinesMatchCapturedStates)
{
	const auto caster = Shadow_Caster_Pipeline(Shadow_Map_Targets(), TerrainShadowMapMode::Cutout);
	EXPECT_EQ(caster.targets.color[0], Render::PixelFormat::R32Float);
	EXPECT_TRUE(caster.depthStencil.depthTest);
	EXPECT_TRUE(caster.depthStencil.depthWrite);
	EXPECT_EQ(caster.depthStencil.depthCompare, Render::CompareFunction::LessEqual);
	EXPECT_FALSE(caster.depthStencil.stencilTest);
	EXPECT_EQ(caster.raster.cull, Render::CullMode::None);
	EXPECT_FALSE(caster.blend[0].enabled);
	EXPECT_EQ(caster.blend[0].writeMask, Render::ColorWriteAll);

	const auto receive = Terrain_Shadow_Receive_Pipeline(Scene_Targets());
	EXPECT_TRUE(receive.depthStencil.depthTest);
	EXPECT_FALSE(receive.depthStencil.depthWrite);
	EXPECT_EQ(receive.depthStencil.depthCompare, Render::CompareFunction::Equal);
	EXPECT_EQ(receive.raster.cull, Render::CullMode::Front);
	EXPECT_EQ(receive.raster.frontFace, Render::FrontFace::Clockwise);
	EXPECT_TRUE(receive.blend[0].enabled);
	EXPECT_EQ(receive.blend[0].sourceColor, Render::BlendFactor::DestinationColor);
	EXPECT_EQ(receive.blend[0].destinationColor, Render::BlendFactor::Zero);
	EXPECT_EQ(receive.blend[0].writeMask, 0x7u);
	auto multisampled = Scene_Targets();
	multisampled.samples = 4;
	const auto receiveMsaa = Terrain_Shadow_Receive_Pipeline(multisampled);
	EXPECT_EQ(receiveMsaa.targets.samples, multisampled.samples);
	EXPECT_EQ(receiveMsaa.depthStencil.depthCompare, Render::CompareFunction::Equal);
	EXPECT_EQ(receiveMsaa.blend[0].sourceColor, Render::BlendFactor::DestinationColor);
}

TEST(RetailShadowLayerSpec, ScorchDecalAndTreeShadowPipelinesMatchCapturedStates)
{
	const auto targets = Scene_Targets();

	const auto scorch = Terrain_Scorch_Pipeline(targets);
	EXPECT_TRUE(scorch.depthStencil.depthTest);
	EXPECT_FALSE(scorch.depthStencil.depthWrite);
	EXPECT_EQ(scorch.depthStencil.depthCompare, Render::CompareFunction::LessEqual);
	EXPECT_EQ(scorch.raster.cull, Render::CullMode::Front);
	EXPECT_TRUE(scorch.blend[0].enabled);
	EXPECT_EQ(scorch.blend[0].sourceColor, Render::BlendFactor::SourceAlpha);
	EXPECT_EQ(scorch.blend[0].destinationColor, Render::BlendFactor::InverseSourceAlpha);
	EXPECT_EQ(scorch.blend[0].writeMask, 0x7u);

	const auto mult = Decal_Pipeline(targets, DecalBlend::Multiplicative);
	EXPECT_EQ(mult.blend[0].sourceColor, Render::BlendFactor::Zero);
	EXPECT_EQ(mult.blend[0].destinationColor, Render::BlendFactor::SourceColor);
	EXPECT_EQ(mult.blend[0].writeMask, 0x7u);

	const auto alpha = Decal_Pipeline(targets, DecalBlend::Alpha);
	EXPECT_EQ(alpha.blend[0].sourceColor, Render::BlendFactor::SourceAlpha);
	EXPECT_EQ(alpha.blend[0].destinationColor, Render::BlendFactor::InverseSourceAlpha);

	const auto additive = Decal_Pipeline(targets, DecalBlend::Additive);
	EXPECT_EQ(additive.blend[0].sourceColor, Render::BlendFactor::One);
	EXPECT_EQ(additive.blend[0].destinationColor, Render::BlendFactor::One);

	const auto tree = Tree_Shadow_Pipeline(targets);
	EXPECT_EQ(tree.raster.cull, Render::CullMode::None);
	EXPECT_FALSE(tree.depthStencil.depthWrite);
	EXPECT_EQ(tree.blend[0].sourceColor, Render::BlendFactor::SourceAlpha);
	EXPECT_EQ(tree.blend[0].destinationColor, Render::BlendFactor::InverseSourceAlpha);
}

TEST(RetailShadowLayerSpec, StencilVolumeFillAndOccludedPipelinesMatchCapturedStates)
{
	const auto targets = Scene_Targets();

	const auto frontGeneral = Shadow_Volume_Pipeline(targets, VolumePass::FrontIncrement, 0x00u);
	EXPECT_EQ(frontGeneral.raster.cull, Render::CullMode::Front);
	EXPECT_EQ(frontGeneral.blend[0].writeMask, 0u);
	EXPECT_FALSE(frontGeneral.blend[0].enabled);
	EXPECT_TRUE(frontGeneral.depthStencil.stencilTest);
	EXPECT_EQ(frontGeneral.depthStencil.stencilReadMask, 0x00u);
	EXPECT_EQ(frontGeneral.depthStencil.stencilWriteMask, 0xffu);
	EXPECT_EQ(frontGeneral.depthStencil.front.compare, Render::CompareFunction::GreaterEqual);
	EXPECT_EQ(frontGeneral.depthStencil.front.pass, Render::StencilOperation::IncrementWrap);
	EXPECT_EQ(frontGeneral.depthStencil.front.fail, Render::StencilOperation::Keep);
	EXPECT_EQ(frontGeneral.depthStencil.front.depthFail, Render::StencilOperation::Keep);

	const auto backSingleBit = Shadow_Volume_Pipeline(targets, VolumePass::BackDecrement, OccludedSingleBitMask);
	EXPECT_EQ(backSingleBit.raster.cull, Render::CullMode::Back);
	EXPECT_EQ(backSingleBit.depthStencil.stencilReadMask, 0x80u);
	EXPECT_EQ(backSingleBit.depthStencil.front.compare, Render::CompareFunction::NotEqual);
	EXPECT_EQ(backSingleBit.depthStencil.front.pass, Render::StencilOperation::DecrementClamp);

	const auto fill = Shadow_Volume_Fill_Pipeline(targets, 0xf8u);
	EXPECT_EQ(fill.topology, Render::Topology::TriangleStrip);
	EXPECT_EQ(fill.depthStencil.depthCompare, Render::CompareFunction::Always);
	EXPECT_EQ(fill.blend[0].sourceColor, Render::BlendFactor::DestinationColor);
	EXPECT_EQ(fill.blend[0].destinationColor, Render::BlendFactor::Zero);
	EXPECT_EQ(fill.blend[0].writeMask, 0x7u);
	EXPECT_EQ(fill.depthStencil.stencilReadMask, 0x07u);
	EXPECT_EQ(fill.depthStencil.front.compare, Render::CompareFunction::LessEqual);
	EXPECT_EQ(fill.depthStencil.front.pass, Render::StencilOperation::Keep);

	const auto tint = Occluded_Stencil_Pipeline(targets, OccludedQuadMode::PlayerTint, 0xf8u);
	EXPECT_EQ(tint.topology, Render::Topology::TriangleStrip);
	EXPECT_EQ(tint.depthStencil.depthCompare, Render::CompareFunction::Always);
	EXPECT_TRUE(tint.blend[0].enabled);
	EXPECT_EQ(tint.blend[0].sourceColor, Render::BlendFactor::SourceAlpha);
	EXPECT_EQ(tint.blend[0].destinationColor, Render::BlendFactor::InverseSourceAlpha);
	EXPECT_EQ(tint.depthStencil.stencilReadMask, 0xffu);
	EXPECT_EQ(tint.depthStencil.front.compare, Render::CompareFunction::Equal);

	const auto clear = Occluded_Stencil_Pipeline(targets, OccludedQuadMode::StencilClear, 0xf8u);
	EXPECT_EQ(clear.topology, Render::Topology::TriangleStrip);
	EXPECT_EQ(clear.depthStencil.depthCompare, Render::CompareFunction::Never);
	EXPECT_FALSE(clear.blend[0].enabled);
	EXPECT_EQ(clear.blend[0].writeMask, 0u);
	EXPECT_EQ(clear.depthStencil.stencilReadMask, 0xf8u);
	EXPECT_EQ(clear.depthStencil.front.compare, Render::CompareFunction::Less);
	EXPECT_EQ(clear.depthStencil.front.fail, Render::StencilOperation::Zero);
	EXPECT_EQ(clear.depthStencil.front.depthFail, Render::StencilOperation::Replace);
	EXPECT_EQ(clear.depthStencil.front.pass, Render::StencilOperation::Replace);
}

TEST(RetailShadowLayerSpec, SamplersConstantsStageMatricesAndScreenQuad)
{
	const auto cutoutSampler = Shadow_Caster_Cutout_Sampler();
	EXPECT_EQ(cutoutSampler.addressU, Render::AddressMode::Wrap);
	EXPECT_EQ(cutoutSampler.minFilter, Render::Filter::Linear);
	EXPECT_EQ(cutoutSampler.mipFilter, Render::MipFilter::None);

	const auto receiveSampler = Terrain_Shadow_Receive_Sampler();
	EXPECT_EQ(receiveSampler.addressU, Render::AddressMode::Clamp);
	EXPECT_EQ(receiveSampler.minFilter, Render::Filter::Nearest);
	EXPECT_EQ(receiveSampler.mipFilter, Render::MipFilter::None);

	const auto scorchPoint = Terrain_Scorch_Sampler(false, false);
	EXPECT_EQ(scorchPoint.minFilter, Render::Filter::Nearest);
	EXPECT_EQ(scorchPoint.mipFilter, Render::MipFilter::Nearest);
	const auto scorchTrilinear = Terrain_Scorch_Sampler(false, true);
	EXPECT_EQ(scorchTrilinear.minFilter, Render::Filter::Linear);
	EXPECT_EQ(scorchTrilinear.mipFilter, Render::MipFilter::Linear);

	float c0[4] = {};
	Render::FixedStageUniforms fixed{};
	Fill_Shadow_Caster_Constants(true, true, c0, fixed);
	EXPECT_FLOAT_EQ(c0[0], 1.0f);
	EXPECT_FLOAT_EQ(c0[1], 255.0f / 256.0f);
	EXPECT_FLOAT_EQ(c0[2], 0.0f);
	EXPECT_FLOAT_EQ(fixed.alphaTest[0], 1.0f);
	EXPECT_FLOAT_EQ(fixed.alphaTest[1], 96.0f);
	EXPECT_FLOAT_EQ(fixed.alphaTest[2], 5.0f);

	Fill_Shadow_Caster_Constants(false, false, c0, fixed);
	EXPECT_FLOAT_EQ(c0[2], -1.0f / 255.0f);
	EXPECT_FLOAT_EQ(fixed.alphaTest[0], 0.0f);

	float rc0[4] = {}, rc1[4] = {}, rc2[4] = {};
	Fill_Terrain_Shadow_Receive_Constants(1500.0f, 0.4f, 0.5f, 0.6f, 1024, rc0, rc1, rc2);
	EXPECT_FLOAT_EQ(rc0[0], 1.0f / 255.0f);
	EXPECT_FLOAT_EQ(rc0[1], 1.5f / 1500.0f);
	EXPECT_FLOAT_EQ(rc0[2], 1.0f);
	EXPECT_FLOAT_EQ(rc1[0], -0.6f);
	EXPECT_FLOAT_EQ(rc1[1], -0.5f);
	EXPECT_FLOAT_EQ(rc1[2], -0.4f);
	EXPECT_FLOAT_EQ(rc1[3], 1.0f);
	EXPECT_FLOAT_EQ(rc2[0], 1024.0f);

	const float identity[4][4] = {
		{1, 0, 0, 0},
		{0, 1, 0, 0},
		{0, 0, 1, 0},
		{0, 0, 0, 1}
	};
	float stageMatrices[4][4][4] = {};
	Fill_Terrain_Shadow_Stage_Matrices(identity, identity, 1024, stageMatrices);
	const float halfTexel = 0.5f / 1024.0f;
	EXPECT_FLOAT_EQ(stageMatrices[0][3][0], -halfTexel);
	EXPECT_FLOAT_EQ(stageMatrices[0][3][1], -halfTexel);
	EXPECT_FLOAT_EQ(stageMatrices[1][3][0], halfTexel);
	EXPECT_FLOAT_EQ(stageMatrices[1][3][1], -halfTexel);
	EXPECT_FLOAT_EQ(stageMatrices[2][3][0], -halfTexel);
	EXPECT_FLOAT_EQ(stageMatrices[2][3][1], halfTexel);
	EXPECT_FLOAT_EQ(stageMatrices[3][3][0], halfTexel);
	EXPECT_FLOAT_EQ(stageMatrices[3][3][1], halfTexel);

	float viewport[4] = {};
	Fill_Screen_Viewport_Register(0.0f, 0.0f, 1024.0f, 768.0f, viewport);
	EXPECT_FLOAT_EQ(viewport[0], 0.0f);
	EXPECT_FLOAT_EQ(viewport[1], 0.0f);
	EXPECT_FLOAT_EQ(viewport[2], 2.0f / 1024.0f);
	EXPECT_FLOAT_EQ(viewport[3], 2.0f / 768.0f);

	ScreenQuadVertex quad[4];
	Build_Screen_Quad(0, 0, 1024, 768, 0x80607080u, quad);
	EXPECT_FLOAT_EQ(quad[0].x, 1024.0f);
	EXPECT_FLOAT_EQ(quad[0].y, 768.0f);
	EXPECT_FLOAT_EQ(quad[1].x, 1024.0f);
	EXPECT_FLOAT_EQ(quad[1].y, 0.0f);
	EXPECT_FLOAT_EQ(quad[2].x, 0.0f);
	EXPECT_FLOAT_EQ(quad[2].y, 768.0f);
	EXPECT_FLOAT_EQ(quad[3].x, 0.0f);
	EXPECT_FLOAT_EQ(quad[3].y, 0.0f);
	for (const auto &vertex : quad)
		EXPECT_EQ(vertex.color, 0x80607080u);

	const auto casterVert = Build_Shadow_Caster_Vertex_Constants(1024.0f, 1024.0f);
	EXPECT_FLOAT_EQ(casterVert.c[RetailShader::FixedRegister::viewport][2], 2.0f / 1024.0f);
	EXPECT_FLOAT_EQ(casterVert.c[RetailShader::FixedRegister::viewport][3], 2.0f / 1024.0f);

	const auto casterPix = Build_Shadow_Caster_Pixel_Constants(true, true);
	EXPECT_FLOAT_EQ(casterPix.c[0][0], 1.0f);
	EXPECT_FLOAT_EQ(casterPix.c[0][2], 0.0f);
	EXPECT_FLOAT_EQ(casterPix.fixed.alphaTest[0], 1.0f);
	EXPECT_FLOAT_EQ(casterPix.fixed.alphaTest[1], 96.0f);
	EXPECT_FLOAT_EQ(casterPix.fixed.alphaTest[2], 5.0f);

	const auto recvVert = Build_Terrain_Shadow_Receive_Vertex_Constants(
		identity, identity, identity, identity, identity, 1024);
	EXPECT_FLOAT_EQ(recvVert.c[RetailShader::FixedRegister::worldView][0], 1.0f);
	EXPECT_FLOAT_EQ(recvVert.c[RetailShader::FixedRegister::projection + 3][3], 1.0f);
	EXPECT_FLOAT_EQ(recvVert.c[RetailShader::FixedRegister::textureMatrix][3], -halfTexel);
	EXPECT_FLOAT_EQ(recvVert.c[RetailShader::FixedRegister::textureMatrix + 4][3], halfTexel);

	const auto recvPix = Build_Terrain_Shadow_Receive_Pixel_Constants(1500.0f, 0.4f, 0.5f, 0.6f, 1024);
	EXPECT_FLOAT_EQ(recvPix.c[0][1], 1.5f / 1500.0f);
	EXPECT_FLOAT_EQ(recvPix.c[1][0], -0.6f);
	EXPECT_FLOAT_EQ(recvPix.c[2][0], 1024.0f);
}

}
