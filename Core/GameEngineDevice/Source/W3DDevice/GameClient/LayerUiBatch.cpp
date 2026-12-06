#include "LayerUiBatch.h"

#include "W3DDevice/GameClient/LayerBuiltinSpirv.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <limits>

namespace RetailFX
{

namespace
{
using namespace Render;

constexpr std::array pixelSpirv{
	BuiltinSpirv::LayerUiBatchTexturedFrag,
	BuiltinSpirv::LayerUiBatchDiffuseFrag,
	BuiltinSpirv::LayerUiBatchGrayscaleFrag,
};
static_assert(pixelSpirv.size() == static_cast<std::size_t>(LayerUiShade::Count));

ShaderId Make_Shader(Device &device, std::span<const std::uint32_t> words, ShaderStage stage, bool sampled, std::string &error)
{
	ShaderDesc desc;
	desc.stage = stage;
	desc.spirv = words.data();
	desc.spirvWords = words.size();
	desc.textureSlotMask = sampled ? 1u : 0u;
	desc.label = stage == ShaderStage::Vertex ? "2D batch vertex" : "2D batch pixel";
	return device.Create_Shader(desc, &error);
}
LayerUiPassOptions Default_Options(PixelFormat targetFormat)
{
	LayerUiPassOptions options;
	options.targets.colorCount = 1;
	options.targets.color[0] = targetFormat;
	return options;
}

std::size_t Cull_Index(CullMode cull)
{
	switch (cull)
	{
	case CullMode::None: return 0;
	case CullMode::Front: return 1;
	case CullMode::Back: return 2;
	}
	return 0;
}
}

LayerUiBatchPass::LayerUiBatchPass(Render::Device &device, Render::PixelFormat targetFormat)
	: LayerUiBatchPass(device, Default_Options(targetFormat))
{}

LayerUiBatchPass::LayerUiBatchPass(Render::Device &device, const LayerUiPassOptions &options)
	: m_device(device), m_options(options)
{}

LayerUiBatchPass::~LayerUiBatchPass()
{
	if (m_vertex)
		m_device.Release_Shader(m_vertex);
	for (const auto shader : m_pixels)
		if (shader)
			m_device.Release_Shader(shader);
}

Render::PipelineId LayerUiBatchPass::Pipeline(LayerUiShade shade, LayerUiBlend mode, Render::CullMode cull, std::string &error)
{
	using namespace Render;
	const auto index = static_cast<std::size_t>(shade);
	auto &pipeline = m_pipelines[index][static_cast<std::size_t>(mode)][Cull_Index(cull)];
	if (pipeline)
		return pipeline;
	if (!m_vertex)
		m_vertex = Make_Shader(m_device, BuiltinSpirv::LayerUiBatchVert, ShaderStage::Vertex, false, error);
	if (!m_vertex)
		return {};
	if (!m_pixels[index])
		m_pixels[index] = Make_Shader(m_device, pixelSpirv[index], ShaderStage::Pixel, shade != LayerUiShade::Diffuse, error);
	if (!m_pixels[index])
		return {};
	if (!m_layout)
	{
		VertexLayoutDesc desc;
		desc.streamCount = 1;
		desc.streams[0].stride = sizeof(LayerUiVertex);
		desc.attributeCount = 3;
		desc.attributes[0] = {0, 0, offsetof(LayerUiVertex, biasedClipPosition), AttributeFormat::Float3};
		desc.attributes[1] = {1, 0, offsetof(LayerUiVertex, uv), AttributeFormat::Float2};
		desc.attributes[2] = {2, 0, offsetof(LayerUiVertex, argb), AttributeFormat::ColorBGRA8};
		m_layout = m_device.Create_Vertex_Layout(desc);
	}
	if (!m_layout)
	{
		error = "Could not create the 2D batch vertex layout";
		return {};
	}

	PipelineDesc desc;
	desc.vertexShader = m_vertex;
	desc.pixelShader = m_pixels[index];
	desc.vertexLayout = m_layout;
	desc.raster.cull = cull;
	desc.raster.frontFace = FrontFace::Clockwise;
	desc.depthStencil.depthTest = m_options.depthTest;
	desc.depthStencil.depthWrite = false;
	desc.depthStencil.depthCompare = CompareFunction::Always;
	auto &blend = desc.blend[0];
	blend.enabled = shade != LayerUiShade::Grayscale && mode != LayerUiBlend::Solid;
	blend.sourceColor = blend.sourceAlpha = BlendFactor::SourceAlpha;
	blend.destinationColor = blend.destinationAlpha = BlendFactor::InverseSourceAlpha;
	blend.writeMask = m_options.writeMask;
	if (mode == LayerUiBlend::Multiply)
	{
		blend.sourceColor = blend.sourceAlpha = BlendFactor::Zero;
		blend.destinationColor = blend.destinationAlpha = BlendFactor::SourceColor;
	}
	if (mode == LayerUiBlend::Additive)
	{
		blend.sourceColor = blend.sourceAlpha = BlendFactor::One;
		blend.destinationColor = blend.destinationAlpha = BlendFactor::One;
	}
	desc.targets = m_options.targets;
	desc.label = m_options.label ? m_options.label : "interface 2D batch";
	pipeline = m_device.Create_Pipeline(desc, &error);
	return pipeline;
}

bool LayerUiBatchPass::Prepare(const LayerUiBatch &batch, LayerUiPreparedBatch &prepared, std::string &error)
{
	using namespace Render;
	prepared = {};
	error.clear();
	if (batch.indices.empty())
		return true;
	if (batch.shade >= LayerUiShade::Count || batch.blend >= LayerUiBlend::Count ||
		(batch.blend == LayerUiBlend::Multiply && batch.shade != LayerUiShade::Textured) ||
		batch.vertices.empty() ||
		batch.vertices.size() > std::numeric_limits<std::uint16_t>::max() + 1u ||
		batch.indices.size() % 3 || batch.indices.size() > std::numeric_limits<std::uint32_t>::max() / sizeof(std::uint16_t) ||
		*std::max_element(batch.indices.begin(), batch.indices.end()) >= batch.vertices.size())
	{
		error = "Invalid indexed 2D batch";
		return false;
	}
	TextureId source;
	if (batch.shade != LayerUiShade::Diffuse)
	{
		if (batch.resolvePreparedTexture)
			source = batch.resolvePreparedTexture();
		if (!source || !batch.sampler)
		{
			error = "Textured 2D batch requires a source texture and sampler";
			return false;
		}
	}
	const auto pipeline = Pipeline(batch.shade, batch.blend, batch.cull, error);
	if (!pipeline)
		return false;
	const auto vertexBytes = static_cast<std::uint32_t>(batch.vertices.size() * sizeof(LayerUiVertex));
	const auto indexBytes = static_cast<std::uint32_t>(batch.indices.size() * sizeof(std::uint16_t));
	const auto vertices = m_device.Allocate_Transient(BufferUsage::Vertex, vertexBytes);
	const auto indices = m_device.Allocate_Transient(BufferUsage::Index, indexBytes);
	if (!vertices || !indices)
	{
		error = "Could not allocate geometry in the current 2D overlay frame";
		return false;
	}
	std::memcpy(vertices.cpu, batch.vertices.data(), vertexBytes);
	std::memcpy(indices.cpu, batch.indices.data(), indexBytes);
	prepared = {pipeline, {vertices.buffer, vertices.offset}, indices.buffer, indices.offset,
		static_cast<std::uint32_t>(batch.indices.size()), {source, batch.sampler}};
	return true;
}

void LayerUiBatchPass::Draw_Prepared(const LayerUiPreparedBatch &prepared,
	std::uint32_t drawableWidth, std::uint32_t drawableHeight)
{
	using namespace Render;
	if (!prepared.indexCount)
		return;
	m_device.Set_Pipeline(prepared.pipeline);
	m_device.Set_Viewport({0.0f, 0.0f, static_cast<float>(drawableWidth), static_cast<float>(drawableHeight), 0.0f, 1.0f});
	m_device.Set_Scissor({0, 0, drawableWidth, drawableHeight});
	m_device.Set_Vertex_Buffers(0, &prepared.vertices, 1);
	m_device.Set_Index_Buffer(prepared.indices, prepared.indexOffset, IndexFormat::UInt16);
	if (prepared.texture.texture)
		m_device.Set_Textures(ShaderStage::Pixel, 0, &prepared.texture, 1);
	m_device.Draw_Indexed({prepared.indexCount});
}

bool LayerUiBatchPass::Draw(const LayerUiBatch &batch, std::uint32_t drawableWidth, std::uint32_t drawableHeight,
	std::string &error)
{
	if (!batch.indices.empty() && (!drawableWidth || !drawableHeight))
	{
		error = "Invalid indexed 2D batch";
		return false;
	}
	LayerUiPreparedBatch prepared;
	if (!Prepare(batch, prepared, error))
		return false;
	Draw_Prepared(prepared, drawableWidth, drawableHeight);
	return true;
}

}
