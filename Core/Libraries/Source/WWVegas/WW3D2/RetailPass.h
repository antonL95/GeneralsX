#pragma once

#include "RenderDevice.h"
#include "RetailShader/EffectState.h"
#include "RetailShader/Translator.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace RetailPass
{

static_assert(sizeof(Render::FixedStageUniforms) == RetailShader::uniformFixedBytes);
static_assert(sizeof(Render::VertexClipUniforms) == RetailShader::uniformClipBytes);

constexpr std::uint32_t Clip_Planes_Offset(const Render::ShaderDesc &desc)
{
	return Render::Uniform_Clip_Offset(desc);
}

struct DynamicState
{
	std::optional<std::uint8_t> stencilReference;
	std::optional<std::array<float, 4>> blendConstant;
	std::optional<bool> scissorTest;
	std::optional<Render::DepthBias> depthBias;
};

struct BoundStages
{
	std::array<std::optional<Render::TextureKind>, RetailShader::textureSlotCount> kinds{};
	std::uint32_t projected = 0;
};

struct Issue
{
	const char *state = nullptr;
	std::string reason;
};

Render::PipelineDesc pipelineFor(const RetailShader::PassState &state, Render::PipelineDesc base,
	std::vector<Issue> *issues = nullptr);
Render::PipelineDesc worldPipelineFor(const RetailShader::PassState &state, Render::PipelineDesc base,
	std::vector<Issue> *issues = nullptr);
DynamicState dynamicFor(const RetailShader::PassState &state);
void fixedUniformsFor(const RetailShader::PassState &state, RetailShader::FixedState &fixed);
Render::SamplerDesc samplerFor(const RetailShader::SamplerState &state, Render::SamplerDesc base = {},
	std::vector<Issue> *issues = nullptr);
Render::SamplerDesc worldSamplerDefaults(std::uint32_t inheritedMaxAnisotropy);

RetailShader::Options optionsFor(const RetailShader::PassState &state, const BoundStages &bound, bool legacyPixelShader,
	RetailShader::Options base = {});

using StateValue = std::function<std::optional<std::uint32_t>(const RetailShader::StateInput &)>;

RetailShader::PassRecord resolvePass(RetailShader::PassRecord record, const StateValue &value,
	std::vector<Issue> *issues = nullptr);

}
