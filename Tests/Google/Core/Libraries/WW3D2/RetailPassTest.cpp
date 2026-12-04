#include "RetailPass.h"

#include <gtest/gtest.h>

#include <vector>

namespace
{

using namespace RetailPass;
using RetailShader::PassState;
using RetailShader::SamplerState;

bool sameFace(const Render::StencilFace &a, const Render::StencilFace &b)
{
	return a.compare == b.compare && a.fail == b.fail && a.depthFail == b.depthFail && a.pass == b.pass;
}

RetailShader::StateInput parameterState(uint32_t operation, const char *name, RetailShader::ValueType type)
{
	RetailShader::StateInput input;
	input.operation = operation;
	input.source = RetailShader::StateSource::Parameter;
	input.type = type;
	input.parameter = name;
	return input;
}

}

TEST(RetailPass, ClipPlanesFollowTheFixedStageUniforms)
{
	Render::ShaderDesc vertex;
	vertex.stage = Render::ShaderStage::Vertex;
	vertex.floatRegisters = 80;
	EXPECT_EQ(Clip_Planes_Offset(vertex), Render::Uniform_Fixed_Offset(vertex) + 304u);
	EXPECT_EQ(Clip_Planes_Offset(vertex) + RetailShader::uniformClipBytes, Render::Uniform_Fixed_Offset(vertex) + 400u);
}

TEST(RetailPass, AnEmptyPassKeepsTheBasePipeline)
{
	Render::PipelineDesc base;
	base.depthStencil.depthCompare = Render::CompareFunction::Greater;
	base.blend[0].enabled = true;
	base.raster.cull = Render::CullMode::None;
	std::vector<Issue> issues;
	const auto pipeline = pipelineFor(PassState{}, base, &issues);
	EXPECT_EQ(pipeline.depthStencil.depthCompare, Render::CompareFunction::Greater);
	EXPECT_TRUE(pipeline.blend[0].enabled);
	EXPECT_FALSE(pipeline.blend[1].enabled);
	EXPECT_EQ(pipeline.raster.cull, Render::CullMode::None);
	EXPECT_EQ(pipeline.raster.frontFace, Render::FrontFace::Clockwise);
	EXPECT_TRUE(issues.empty());
}

TEST(RetailPass, BlendAppliesToEveryTargetAndAlphaFollowsColourUnlessSeparate)
{
	PassState state;
	state.blend = true;
	state.sourceColor = RetailShader::BlendFactor::SourceAlpha;
	state.destinationColor = RetailShader::BlendFactor::InverseSourceAlpha;
	state.sourceAlpha = RetailShader::BlendFactor::One;
	state.writeMask[1] = 0x7;
	auto pipeline = pipelineFor(state, {});
	for (const auto &target : pipeline.blend)
	{
		EXPECT_TRUE(target.enabled);
		EXPECT_EQ(target.sourceColor, Render::BlendFactor::SourceAlpha);
		EXPECT_EQ(target.sourceAlpha, Render::BlendFactor::SourceAlpha);
		EXPECT_EQ(target.destinationAlpha, Render::BlendFactor::InverseSourceAlpha);
	}
	EXPECT_EQ(pipeline.blend[0].writeMask, Render::ColorWriteAll);
	EXPECT_EQ(pipeline.blend[1].writeMask, 0x7);
	state.separateAlpha = true;
	state.alphaOperation = RetailShader::BlendOperation::Max;
	pipeline = pipelineFor(state, {});
	EXPECT_EQ(pipeline.blend[0].sourceAlpha, Render::BlendFactor::One);
	EXPECT_EQ(pipeline.blend[0].destinationAlpha, Render::BlendFactor::Zero);
	EXPECT_EQ(pipeline.blend[0].alphaOperation, Render::BlendOperation::Max);
	EXPECT_EQ(pipeline.blend[0].colorOperation, Render::BlendOperation::Add);
}

TEST(RetailPass, OneSidedStencilUsesTheFrontOperationsOnBothFaces)
{
	PassState state;
	state.stencilTest = true;
	state.stencilFront.compare = RetailShader::Compare::Equal;
	state.stencilFront.pass = RetailShader::StencilOperation::IncrementClamp;
	state.stencilBack.pass = RetailShader::StencilOperation::DecrementWrap;
	state.stencilReadMask = 0x0f;
	auto pipeline = pipelineFor(state, {});
	EXPECT_TRUE(pipeline.depthStencil.stencilTest);
	EXPECT_EQ(pipeline.depthStencil.front.compare, Render::CompareFunction::Equal);
	EXPECT_TRUE(sameFace(pipeline.depthStencil.front, pipeline.depthStencil.back));
	EXPECT_EQ(pipeline.depthStencil.stencilReadMask, 0x0f);
	state.stencilTwoSided = true;
	pipeline = pipelineFor(state, {});
	EXPECT_EQ(pipeline.depthStencil.back.pass, Render::StencilOperation::DecrementWrap);
	EXPECT_EQ(pipeline.depthStencil.back.compare, Render::CompareFunction::Always);
}

TEST(RetailPass, RasterStateCullFillClipAndBias)
{
	PassState state;
	state.cull = RetailShader::CullMode::Front;
	state.fill = RetailShader::FillMode::Wireframe;
	state.clipPlaneMask = 0xff;
	state.slopeDepthBias = 1.5f;
	std::vector<Issue> issues;
	auto pipeline = pipelineFor(state, {}, &issues);
	EXPECT_EQ(pipeline.raster.cull, Render::CullMode::Front);
	EXPECT_EQ(pipeline.raster.fill, Render::FillMode::Wireframe);
	EXPECT_EQ(pipeline.raster.clipPlaneMask, 0x3fu);
	EXPECT_TRUE(pipeline.raster.depthBias);
	EXPECT_TRUE(issues.empty());
	state.fill = RetailShader::FillMode::Point;
	state.srgbWrite = true;
	state.depthBias = 0.0f;
	state.slopeDepthBias = 0.0f;
	pipeline = pipelineFor(state, pipeline, &issues);
	EXPECT_EQ(pipeline.raster.fill, Render::FillMode::Wireframe);
	EXPECT_FALSE(pipeline.raster.depthBias);
	ASSERT_EQ(issues.size(), 2u);
	EXPECT_STREQ(issues[0].state, "FillMode");
	EXPECT_STREQ(issues[1].state, "SRGBWriteEnable");
}

TEST(RetailPass, DynamicStateCarriesReferenceConstantScissorAndBias)
{
	PassState state;
	EXPECT_FALSE(dynamicFor(state).depthBias);
	state.stencilReference = 3;
	state.blendConstant = std::array<float, 4>{0.25f, 0.5f, 0.75f, 1.0f};
	state.scissorTest = true;
	state.depthBias = -0.0001f;
	const auto dynamic = dynamicFor(state);
	EXPECT_EQ(dynamic.stencilReference, 3);
	EXPECT_EQ((*dynamic.blendConstant)[2], 0.75f);
	EXPECT_EQ(dynamic.scissorTest, true);
	ASSERT_TRUE(dynamic.depthBias);
	EXPECT_EQ(dynamic.depthBias->constant, -0.0001f);
	EXPECT_EQ(dynamic.depthBias->slope, 0.0f);
}

TEST(RetailPass, FixedUniformsTakeAlphaTestFogAndBump)
{
	RetailShader::FixedState fixed;
	PassState state;
	state.alphaTest = true;
	state.alphaReference = 96;
	state.alphaCompare = RetailShader::Compare::GreaterEqual;
	state.fog = true;
	state.fogTable = RetailShader::FogFormula::Linear;
	state.fogStart = 10.0f;
	state.fogEnd = 200.0f;
	state.fogColor = std::array<float, 4>{0.5f, 0.25f, 0.125f, 1.0f};
	state.stages[1].bumpMatrix = std::array<float, 4>{1.0f, 2.0f, 3.0f, 4.0f};
	state.stages[1].bumpScale = 0.5f;
	fixedUniformsFor(state, fixed);
	EXPECT_EQ(fixed.alphaTest[0], 1.0f);
	EXPECT_EQ(fixed.alphaTest[1], 96.0f);
	EXPECT_EQ(fixed.alphaTest[2], 7.0f);
	EXPECT_EQ(fixed.fog[0], 4.0f);
	EXPECT_EQ(fixed.fog[1], 10.0f);
	EXPECT_EQ(fixed.fog[2], 200.0f);
	EXPECT_EQ(fixed.fogColor[1], 0.25f);
	EXPECT_EQ(fixed.bumpMatrix[1][3], 4.0f);
	EXPECT_EQ(fixed.bumpLuminance[1][0], 0.5f);

	PassState off;
	off.fog = false;
	fixedUniformsFor(off, fixed);
	EXPECT_EQ(fixed.fog[0], 0.0f);
	PassState vertexFog;
	vertexFog.fog = true;
	fixedUniformsFor(vertexFog, fixed);
	EXPECT_EQ(fixed.fog[0], 1.0f);
	PassState exp2;
	exp2.fogTable = RetailShader::FogFormula::Exp2;
	fixedUniformsFor(exp2, fixed);
	EXPECT_EQ(fixed.fog[0], 3.0f);
}

TEST(RetailPass, SamplersMapAddressFilterLodAndBorderPresets)
{
	SamplerState state;
	state.addressU = RetailShader::AddressMode::Clamp;
	state.addressV = RetailShader::AddressMode::Border;
	state.minFilter = RetailShader::Filter::Anisotropic;
	state.mipFilter = RetailShader::MipFilter::None;
	state.maxMipLevel = 2;
	state.maxAnisotropy = 8;
	state.borderColor = std::array<float, 4>{1.0f, 1.0f, 1.0f, 1.0f};
	std::vector<Issue> issues;
	auto sampler = samplerFor(state, {}, &issues);
	EXPECT_EQ(sampler.addressU, Render::AddressMode::Clamp);
	EXPECT_EQ(sampler.addressV, Render::AddressMode::Border);
	EXPECT_EQ(sampler.addressW, Render::AddressMode::Wrap);
	EXPECT_EQ(sampler.minFilter, Render::Filter::Anisotropic);
	EXPECT_EQ(sampler.magFilter, Render::Filter::Linear);
	EXPECT_EQ(sampler.mipFilter, Render::MipFilter::None);
	EXPECT_EQ(sampler.minLod, 2.0f);
	EXPECT_EQ(sampler.maxAnisotropy, 8u);
	EXPECT_EQ(sampler.border, Render::BorderColor::OpaqueWhite);
	EXPECT_TRUE(issues.empty());
	state.borderColor = std::array<float, 4>{1.0f, 0.0f, 0.0f, 1.0f};
	state.srgb = true;
	state.maxAnisotropy = 0;
	sampler = samplerFor(state, sampler, &issues);
	EXPECT_EQ(sampler.border, Render::BorderColor::OpaqueWhite);
	EXPECT_EQ(sampler.maxAnisotropy, 1u);
	ASSERT_EQ(issues.size(), 2u);
	EXPECT_STREQ(issues[0].state, "BorderColor");
	EXPECT_STREQ(issues[1].state, "SRGBTexture");
}

TEST(RetailPass, ResolveAppliesDeferredParametersAndReportsMissingOnes)
{
	const std::vector<RetailShader::StateInput> states = {
		parameterState(13, "BlendOn", RetailShader::ValueType::Bool),
		parameterState(0, "DepthOn", RetailShader::ValueType::Int),
	};
	auto record = RetailShader::decodePass(states);
	ASSERT_EQ(record.deferred.size(), 2u);
	std::vector<Issue> issues;
	const auto resolved = resolvePass(record, [](const RetailShader::StateInput &input) -> std::optional<uint32_t> {
		if (input.parameter == "BlendOn")
			return 1u;
		return std::nullopt;
	}, &issues);
	EXPECT_TRUE(resolved.deferred.empty());
	EXPECT_EQ(resolved.state.blend, true);
	EXPECT_FALSE(resolved.state.depthTest.has_value());
	ASSERT_EQ(issues.size(), 1u);
	EXPECT_NE(issues[0].reason.find("DepthOn"), std::string::npos);
	EXPECT_EQ(record.deferred.size(), 2u);
	EXPECT_EQ(pipelineFor(resolved.state, {}).blend[0].enabled, true);
}
