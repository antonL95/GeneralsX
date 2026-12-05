#pragma once

#include "W3DDevice/GameClient/RetailEffectDraw.h"
#include "WW3D2/RenderDevice.h"
#include "WW3D2/RetailPass.h"

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace RetailFX
{

struct PcaWaterTextureSource
{
	unsigned slot;
	Render::TextureKind kind;
	std::function<Render::TextureId()> bind;
};

struct PcaWaterSurface
{
	std::vector<WaterVertex> vertices;
	std::vector<std::uint16_t> indices;
	std::vector<PcaWaterTextureSource> textures;
};

struct PcaWaterTexture
{
	Render::TextureId id;
	Render::TextureKind kind;
};

using FindPcaWaterTexture = std::function<std::optional<PcaWaterTexture>(std::string_view)>;

bool Bind_Pca_Water_Textures(PcaWaterSurface &surface, const RetailShader::PassRecord &state,
	Render::TextureId reflection, const FindPcaWaterTexture &findTexture);

class RetailPcaWaterPass
{
public:
	explicit RetailPcaWaterPass(Render::Device &device);
	~RetailPcaWaterPass();
	RetailPcaWaterPass(const RetailPcaWaterPass &) = delete;
	RetailPcaWaterPass &operator=(const RetailPcaWaterPass &) = delete;

	bool Setup(const Program &vertex, const Program &pixel, const RetailShader::PassRecord &state,
		const PcaWaterSurface &surface, const Render::TargetFormats &targets, bool additive, std::string &error);
	bool Draw(const PcaWaterSurface &surface, const SetBinding &setBinding);

private:
	struct Stage
	{
		Program program;
		Render::ShaderId shader;
		RetailShader::UniformLayout layout;
	};

	void Load_Uniforms(const Stage &stage, Render::ShaderStage shaderStage, const Registers &registers,
		const Render::TransientAllocation &allocation) const;

	Render::Device &m_device;
	Stage m_vertex;
	Stage m_pixel;
	RetailShader::FixedState m_fixed;
	RetailPass::DynamicState m_dynamic;
	std::array<Render::SamplerId, RetailShader::textureSlotCount> m_samplers{};
	RetailPass::BoundStages m_bound;
	Render::PipelineId m_pipeline;
};

}
