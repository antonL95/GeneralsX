#pragma once

#include "WW3D2/RenderDevice.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace RetailFX
{

struct LayerUiVertex
{
	std::array<float, 3> biasedClipPosition;
	std::array<float, 2> uv;
	std::uint32_t argb;
};

enum class LayerUiShade : std::uint8_t
{
	Textured,
	Diffuse,
	Grayscale,
	Count,
};

enum class LayerUiBlend : std::uint8_t
{
	Alpha,
	Multiply,
	Additive,
	Solid,
	Count,
};

struct LayerUiBatch
{
	std::vector<LayerUiVertex> vertices;
	std::vector<std::uint16_t> indices;
	LayerUiShade shade = LayerUiShade::Textured;
	std::function<Render::TextureId()> resolvePreparedTexture;
	Render::SamplerId sampler;
	LayerUiBlend blend = LayerUiBlend::Alpha;
	Render::CullMode cull = Render::CullMode::None;
};

struct LayerUiPassOptions
{
	Render::TargetFormats targets;
	bool depthTest = false;
	std::uint8_t writeMask = Render::ColorWriteAll;
	const char *label = "interface 2D batch";
};

struct LayerUiPreparedBatch
{
	Render::PipelineId pipeline;
	Render::VertexBufferBinding vertices;
	Render::BufferId indices;
	std::uint32_t indexOffset = 0;
	std::uint32_t indexCount = 0;
	Render::TextureBinding texture;
};

class LayerUiBatchPass
{
public:
	LayerUiBatchPass(Render::Device &device, Render::PixelFormat targetFormat);
	LayerUiBatchPass(Render::Device &device, const LayerUiPassOptions &options);
	~LayerUiBatchPass();
	LayerUiBatchPass(const LayerUiBatchPass &) = delete;
	LayerUiBatchPass &operator=(const LayerUiBatchPass &) = delete;

	bool Draw(const LayerUiBatch &batch, std::uint32_t drawableWidth, std::uint32_t drawableHeight, std::string &error);
	bool Prepare(const LayerUiBatch &batch, LayerUiPreparedBatch &prepared, std::string &error);
	void Draw_Prepared(const LayerUiPreparedBatch &prepared, std::uint32_t drawableWidth, std::uint32_t drawableHeight);

private:
	Render::PipelineId Pipeline(LayerUiShade shade, LayerUiBlend blend, Render::CullMode cull, std::string &error);

	Render::Device &m_device;
	const LayerUiPassOptions m_options;
	Render::ShaderId m_vertex;
	Render::VertexLayoutId m_layout;
	std::array<Render::ShaderId, static_cast<std::size_t>(LayerUiShade::Count)> m_pixels{};
	using CullPipelines = std::array<Render::PipelineId, 3>;
	using BlendPipelines = std::array<CullPipelines, static_cast<std::size_t>(LayerUiBlend::Count)>;
	std::array<BlendPipelines, static_cast<std::size_t>(LayerUiShade::Count)> m_pipelines{};
};

}
