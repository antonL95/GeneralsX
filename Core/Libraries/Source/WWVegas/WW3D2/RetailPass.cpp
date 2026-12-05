#include "RetailPass.h"

#include <cstring>
#include <utility>

namespace RetailPass
{
namespace
{

using RetailShader::PassState;
using RetailShader::SamplerState;

static_assert(sizeof(Render::FixedStageUniforms) == RetailShader::uniformFixedBytes);
static_assert(RetailShader::uniformClipBytes == Render::MaxClipPlanes * 4 * sizeof(float));
static_assert(RetailShader::clipPlaneSlots == Render::MaxClipPlanes);
static_assert(RetailShader::colorTargetCount == Render::MaxColorTargets);

constexpr Render::ShaderDesc layoutProbe(std::uint32_t floats, std::uint32_t ints)
{
	Render::ShaderDesc desc;
	desc.floatRegisters = floats;
	desc.intRegisters = ints;
	return desc;
}

constexpr RetailShader::UniformLayout libraryLayout(std::uint32_t floats, std::uint32_t ints)
{
	RetailShader::UniformLayout layout;
	layout.floatRegisters = floats;
	layout.intRegisters = ints;
	return layout;
}

static_assert(Render::Uniform_Fixed_Offset(layoutProbe(0, 0)) == libraryLayout(0, 0).fixedOffset());
static_assert(Render::Uniform_Fixed_Offset(layoutProbe(80, 0)) == libraryLayout(80, 0).fixedOffset());
static_assert(Render::Uniform_Fixed_Offset(layoutProbe(256, 16)) == libraryLayout(256, 16).fixedOffset());
static_assert(Clip_Planes_Offset(layoutProbe(80, 0)) == libraryLayout(80, 0).bytes());

template <typename To, typename From>
constexpr To sameOrder(From value)
{
	return static_cast<To>(static_cast<std::uint8_t>(value));
}

static_assert(sameOrder<Render::BlendFactor>(RetailShader::BlendFactor::InverseConstantColor) ==
	Render::BlendFactor::InverseConstantColor);
static_assert(sameOrder<Render::BlendFactor>(RetailShader::BlendFactor::SourceAlphaSaturate) ==
	Render::BlendFactor::SourceAlphaSaturate);
static_assert(sameOrder<Render::BlendOperation>(RetailShader::BlendOperation::Max) == Render::BlendOperation::Max);
static_assert(sameOrder<Render::CompareFunction>(RetailShader::Compare::Always) == Render::CompareFunction::Always);
static_assert(sameOrder<Render::CompareFunction>(RetailShader::Compare::LessEqual) == Render::CompareFunction::LessEqual);
static_assert(sameOrder<Render::StencilOperation>(RetailShader::StencilOperation::DecrementWrap) ==
	Render::StencilOperation::DecrementWrap);
static_assert(sameOrder<Render::StencilOperation>(RetailShader::StencilOperation::Invert) == Render::StencilOperation::Invert);
static_assert(sameOrder<Render::CullMode>(RetailShader::CullMode::Front) == Render::CullMode::Front);
static_assert(sameOrder<Render::CullMode>(RetailShader::CullMode::Back) == Render::CullMode::Back);
static_assert(sameOrder<Render::AddressMode>(RetailShader::AddressMode::MirrorOnce) == Render::AddressMode::MirrorOnce);
static_assert(sameOrder<Render::AddressMode>(RetailShader::AddressMode::Border) == Render::AddressMode::Border);
static_assert(sameOrder<Render::Filter>(RetailShader::Filter::Anisotropic) == Render::Filter::Anisotropic);
static_assert(sameOrder<Render::MipFilter>(RetailShader::MipFilter::Linear) == Render::MipFilter::Linear);
static_assert(sameOrder<RetailShader::TextureKind>(Render::TextureKind::Cube) == RetailShader::TextureKind::Cube);
static_assert(sameOrder<RetailShader::TextureKind>(Render::TextureKind::Volume) == RetailShader::TextureKind::Volume);
static_assert(RetailShader::stageStateCount <= RetailShader::textureSlotCount);

constexpr std::uint32_t clipPlaneBits = (1u << Render::MaxClipPlanes) - 1;

void report(std::vector<Issue> *issues, const char *state, std::string reason)
{
	if (issues)
		issues->push_back({state, std::move(reason)});
}

template <typename To, typename From>
void assign(To &target, const std::optional<From> &value)
{
	if (value)
		target = sameOrder<To>(*value);
}

void applyFace(Render::StencilFace &face, const RetailShader::StencilFaceState &state)
{
	assign(face.compare, state.compare);
	assign(face.fail, state.fail);
	assign(face.depthFail, state.depthFail);
	assign(face.pass, state.pass);
}

void applyBlend(Render::ColorTargetBlend &target, const PassState &state, bool separateAlpha)
{
	if (state.blend)
		target.enabled = *state.blend;
	assign(target.sourceColor, state.sourceColor);
	assign(target.destinationColor, state.destinationColor);
	assign(target.colorOperation, state.colorOperation);
	if (separateAlpha)
	{
		assign(target.sourceAlpha, state.sourceAlpha);
		assign(target.destinationAlpha, state.destinationAlpha);
		assign(target.alphaOperation, state.alphaOperation);
		return;
	}
	target.sourceAlpha = target.sourceColor;
	target.destinationAlpha = target.destinationColor;
	target.alphaOperation = target.colorOperation;
}

std::optional<Render::BorderColor> borderPreset(const std::array<float, 4> &color)
{
	const auto is = [&](float r, float g, float b, float a) {
		return color[0] == r && color[1] == g && color[2] == b && color[3] == a;
	};
	if (is(0.0f, 0.0f, 0.0f, 0.0f))
		return Render::BorderColor::TransparentBlack;
	if (is(0.0f, 0.0f, 0.0f, 1.0f))
		return Render::BorderColor::OpaqueBlack;
	if (is(1.0f, 1.0f, 1.0f, 1.0f))
		return Render::BorderColor::OpaqueWhite;
	return std::nullopt;
}

std::string colorText(const std::array<float, 4> &color)
{
	return std::to_string(color[0]) + " " + std::to_string(color[1]) + " " + std::to_string(color[2]) + " " +
		std::to_string(color[3]);
}

}

Render::PipelineDesc pipelineFor(const PassState &state, Render::PipelineDesc base, std::vector<Issue> *issues)
{
	auto &depth = base.depthStencil;
	if (state.depthTest)
		depth.depthTest = *state.depthTest;
	if (state.depthWrite)
		depth.depthWrite = *state.depthWrite;
	assign(depth.depthCompare, state.depthCompare);
	if (state.stencilTest)
		depth.stencilTest = *state.stencilTest;
	applyFace(depth.front, state.stencilFront);
	if (state.stencilTwoSided.value_or(false))
		applyFace(depth.back, state.stencilBack);
	else
		depth.back = depth.front;
	if (state.stencilReadMask)
		depth.stencilReadMask = *state.stencilReadMask;
	if (state.stencilWriteMask)
		depth.stencilWriteMask = *state.stencilWriteMask;

	const bool separateAlpha = state.separateAlpha.value_or(false);
	for (std::uint32_t target = 0; target < Render::MaxColorTargets; ++target)
	{
		applyBlend(base.blend[target], state, separateAlpha);
		if (state.writeMask[target])
			base.blend[target].writeMask = *state.writeMask[target] & Render::ColorWriteAll;
	}

	auto &raster = base.raster;
	raster.frontFace = Render::FrontFace::Clockwise;
	assign(raster.cull, state.cull);
	if (state.fill == RetailShader::FillMode::Point)
		report(issues, "FillMode", "point fill has no equivalent, the pass keeps its fill mode");
	else if (state.fill)
		raster.fill = *state.fill == RetailShader::FillMode::Wireframe ? Render::FillMode::Wireframe : Render::FillMode::Solid;
	if (state.clipPlaneMask)
		raster.clipPlaneMask = *state.clipPlaneMask & clipPlaneBits;
	if (state.depthBias || state.slopeDepthBias)
		raster.depthBias = state.depthBias.value_or(0.0f) != 0.0f || state.slopeDepthBias.value_or(0.0f) != 0.0f;
	if (state.srgbWrite.value_or(false))
		report(issues, "SRGBWriteEnable", "sRGB writes have no equivalent yet");
	return base;
}

DynamicState dynamicFor(const PassState &state)
{
	DynamicState dynamic;
	dynamic.stencilReference = state.stencilReference;
	dynamic.blendConstant = state.blendConstant;
	dynamic.scissorTest = state.scissorTest;
	if (state.depthBias || state.slopeDepthBias)
		dynamic.depthBias = Render::DepthBias{state.depthBias.value_or(0.0f), state.slopeDepthBias.value_or(0.0f), 0.0f};
	return dynamic;
}

void fixedUniformsFor(const PassState &state, RetailShader::FixedState &fixed)
{
	if (state.alphaTest)
		fixed.alphaTest[0] = *state.alphaTest ? 1.0f : 0.0f;
	if (state.alphaReference)
		fixed.alphaTest[1] = static_cast<float>(*state.alphaReference);
	if (state.alphaCompare)
		fixed.alphaTest[2] = static_cast<float>(static_cast<std::uint8_t>(*state.alphaCompare) + 1);
	if (state.fogColor)
		std::memcpy(fixed.fogColor, state.fogColor->data(), sizeof(fixed.fogColor));
	if (state.fogStart)
		fixed.fog[1] = *state.fogStart;
	if (state.fogEnd)
		fixed.fog[2] = *state.fogEnd;
	if (state.fogDensity)
		fixed.fog[3] = *state.fogDensity;
	if (state.fog || state.fogTable)
	{
		const int mode = static_cast<int>(fixed.fog[0]);
		const bool enabled = state.fog.value_or(mode != 0);
		const auto table = state.fogTable.value_or(mode >= 2 ? static_cast<RetailShader::FogFormula>(mode - 1)
														 : RetailShader::FogFormula::None);
		fixed.fog[0] = !enabled ? 0.0f : table == RetailShader::FogFormula::None ? 1.0f : static_cast<float>(static_cast<int>(table) + 1);
	}
	for (std::uint32_t stage = 0; stage < RetailShader::bumpStageCount && stage < RetailShader::stageStateCount; ++stage)
	{
		const auto &bump = state.stages[stage];
		if (bump.bumpMatrix)
			std::memcpy(fixed.bumpMatrix[stage], bump.bumpMatrix->data(), sizeof(fixed.bumpMatrix[stage]));
		if (bump.bumpScale)
			fixed.bumpLuminance[stage][0] = *bump.bumpScale;
		if (bump.bumpOffset)
			fixed.bumpLuminance[stage][1] = *bump.bumpOffset;
	}
}

Render::SamplerDesc samplerFor(const SamplerState &state, Render::SamplerDesc base, std::vector<Issue> *issues)
{
	assign(base.addressU, state.addressU);
	assign(base.addressV, state.addressV);
	assign(base.addressW, state.addressW);
	assign(base.minFilter, state.minFilter);
	assign(base.magFilter, state.magFilter);
	assign(base.mipFilter, state.mipFilter);
	if (state.mipLodBias)
		base.mipLodBias = *state.mipLodBias;
	if (state.maxMipLevel)
		base.minLod = static_cast<float>(*state.maxMipLevel);
	if (state.maxAnisotropy)
		base.maxAnisotropy = *state.maxAnisotropy == 0 ? 1 : *state.maxAnisotropy;
	if (state.borderColor)
	{
		if (const auto preset = borderPreset(*state.borderColor))
			base.border = *preset;
		else
			report(issues, "BorderColor", "border colour " + colorText(*state.borderColor) + " is not a preset, the sampler keeps its border");
	}
	if (state.srgb.value_or(false))
		report(issues, "SRGBTexture", "sRGB sampling has no equivalent yet");
	return base;
}

Render::PipelineDesc worldPipelineFor(const RetailShader::PassState &state, Render::PipelineDesc base,
	std::vector<Issue> *issues)
{
	auto desc = pipelineFor(state, std::move(base), issues);
	desc.blend[0].writeMask &= Render::ColorWriteRed | Render::ColorWriteGreen | Render::ColorWriteBlue;
	return desc;
}

Render::SamplerDesc worldSamplerDefaults(std::uint32_t inheritedMaxAnisotropy)
{
	Render::SamplerDesc defaults;
	defaults.minFilter = defaults.magFilter = Render::Filter::Nearest;
	defaults.mipFilter = Render::MipFilter::None;
	defaults.maxAnisotropy = std::max(1u, inheritedMaxAnisotropy);
	return defaults;
}

RetailShader::Options optionsFor(const PassState &state, const BoundStages &bound, bool legacyPixelShader,
	RetailShader::Options base)
{
	base.textureKinds = {};
	base.projectedTextures = 0;
	if (!legacyPixelShader)
		return base;
	for (std::uint32_t slot = 0; slot < RetailShader::textureSlotCount; ++slot)
		if (bound.kinds[slot])
			base.textureKinds[slot] = sameOrder<RetailShader::TextureKind>(*bound.kinds[slot]);
	std::uint32_t projected = bound.projected & ((1u << RetailShader::stageStateCount) - 1);
	for (std::uint32_t stage = 0; stage < RetailShader::stageStateCount; ++stage)
		if (const auto flag = state.stages[stage].projected)
			projected = *flag ? projected | 1u << stage : projected & ~(1u << stage);
	base.projectedTextures = projected;
	return base;
}

RetailShader::PassRecord resolvePass(RetailShader::PassRecord record, const StateValue &value, std::vector<Issue> *issues)
{
	auto deferred = std::move(record.deferred);
	record.deferred.clear();
	for (const auto &state : deferred)
	{
		const auto word = value(state.input);
		if (!word)
		{
			report(issues, RetailShader::effectState(state.input.operation).name,
				state.input.parameter.empty() ? "expression has no value" : "parameter " + state.input.parameter + " has no value");
			continue;
		}
		if (!RetailShader::applyState(record, state.input, *word))
			report(issues, RetailShader::effectState(state.input.operation).name, "value " + std::to_string(*word) + " is not supported");
	}
	return record;
}

}
