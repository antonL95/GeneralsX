#include "SmudgeBackdropPass.h"

#include "RetailShader/Spirv.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>

namespace RetailFX
{

namespace
{
using namespace Render;

constexpr std::array<std::uint32_t, 12> fanIndices{0, 4, 3, 3, 4, 2, 2, 4, 1, 1, 4, 0};

constexpr const char *vertexSource = R"(#version 450
layout(location = 0) in vec4 clipPosition;
layout(location = 1) in vec2 backdropUV;
layout(location = 2) in float opacity;
layout(location = 0) out vec2 uv;
layout(location = 1) out float alpha;
void main()
{
	gl_Position = clipPosition;
	uv = backdropUV;
	alpha = opacity;
}
)";

constexpr const char *pixelSource = R"(#version 450
layout(set = 0, binding = 2) uniform sampler2D backdrop;
layout(location = 0) in vec2 uv;
layout(location = 1) in float alpha;
layout(location = 0) out vec4 colour;
void main()
{
	colour = vec4(texture(backdrop, uv).rgb, alpha);
}
)";

ShaderId Make_Shader(Device &device, const char *source, ShaderStage stage, std::string &error)
{
	const bool pixel = stage == ShaderStage::Pixel;
	const auto words = RetailShader::spirvFromGlsl(source, pixel, error);
	if (!words)
		return {};
	ShaderDesc desc;
	desc.stage = stage;
	desc.spirv = words->data();
	desc.spirvWords = words->size();
	desc.textureSlotMask = pixel ? 1u : 0u;
	desc.label = pixel ? "smudge backdrop pixel" : "smudge backdrop vertex";
	return device.Create_Shader(desc, &error);
}
}

SmudgeBackdropPass::SmudgeBackdropPass(Render::Device &device) : m_device(device) {}

SmudgeBackdropPass::~SmudgeBackdropPass()
{
	if (m_backdrop)
		m_device.Release_Texture(m_backdrop);
	if (m_vertex)
		m_device.Release_Shader(m_vertex);
	if (m_pixel)
		m_device.Release_Shader(m_pixel);
}

bool SmudgeBackdropPass::Create_Pipeline(Render::PixelFormat color, Render::PixelFormat depth, std::string &error)
{
	using namespace Render;
	if (!m_vertex)
		m_vertex = Make_Shader(m_device, vertexSource, ShaderStage::Vertex, error);
	if (!m_vertex)
		return false;
	if (!m_pixel)
		m_pixel = Make_Shader(m_device, pixelSource, ShaderStage::Pixel, error);
	if (!m_pixel)
		return false;
	if (!m_sampler)
	{
		SamplerDesc desc;
		desc.addressU = desc.addressV = AddressMode::Clamp;
		desc.minFilter = desc.magFilter = Filter::Linear;
		desc.mipFilter = MipFilter::None;
		m_sampler = m_device.Create_Sampler(desc);
	}
	if (!m_sampler)
	{
		error = "Could not create smudge backdrop sampler";
		return false;
	}

	VertexLayoutDesc layout;
	layout.attributeCount = 3;
	layout.attributes[0] = {0, 0, offsetof(SmudgeLayerVertex, clipPosition), AttributeFormat::Float4};
	layout.attributes[1] = {1, 0, offsetof(SmudgeLayerVertex, backdropUV), AttributeFormat::Float2};
	layout.attributes[2] = {2, 0, offsetof(SmudgeLayerVertex, opacity), AttributeFormat::Float1};
	layout.streamCount = 1;
	layout.streams[0].stride = sizeof(SmudgeLayerVertex);
	PipelineDesc desc;
	desc.vertexShader = m_vertex;
	desc.pixelShader = m_pixel;
	desc.vertexLayout = m_device.Create_Vertex_Layout(layout);
	desc.raster.cull = CullMode::None;
	desc.depthStencil.depthTest = depth != PixelFormat::Undefined;
	desc.depthStencil.depthWrite = false;
	desc.blend[0].enabled = true;
	desc.blend[0].sourceColor = desc.blend[0].sourceAlpha = BlendFactor::SourceAlpha;
	desc.blend[0].destinationColor = desc.blend[0].destinationAlpha = BlendFactor::InverseSourceAlpha;
	desc.targets.colorCount = 1;
	desc.targets.color[0] = color;
	desc.targets.depth = depth;
	desc.label = "smudge backdrop";
	m_pipeline = m_device.Create_Pipeline(desc, &error);
	if (!m_pipeline)
		return false;
	m_colorFormat = color;
	m_depthFormat = depth;
	return true;
}

bool SmudgeBackdropPass::Prepare_Backdrop(const Render::TextureDesc &sceneDesc, std::string &error)
{
	if (m_backdrop && m_backdropDesc.width == sceneDesc.width && m_backdropDesc.height == sceneDesc.height)
		return true;
	Render::TextureDesc desc;
	desc.format = sceneDesc.format;
	desc.width = sceneDesc.width;
	desc.height = sceneDesc.height;
	desc.usage = Render::TextureUsage::Sampled | Render::TextureUsage::CopyDestination | Render::TextureUsage::CopySource;
	desc.label = "smudge backdrop copy";
	const auto backdrop = m_device.Create_Texture(desc);
	if (!backdrop)
	{
		error = "Could not allocate the smudge backdrop";
		return false;
	}
	if (m_backdrop)
		m_device.Release_Texture(m_backdrop);
	m_backdropDesc = desc;
	m_backdrop = backdrop;
	return true;
}

bool SmudgeBackdropPass::Draw_After_Scene(Render::TextureId sceneColor, const Render::TextureDesc &sceneDesc,
	Render::TextureId sceneDepth, Render::PixelFormat depthFormat, std::span<const SmudgeLayerFan> fans,
	std::string &error)
{
	using namespace Render;
	error.clear();
	if (fans.empty())
		return true;
	constexpr auto maxBytes = std::numeric_limits<std::uint32_t>::max();
	if (!sceneColor || sceneDesc.kind != TextureKind::Texture2D || sceneDesc.samples != 1 ||
		sceneDesc.width == 0 || sceneDesc.height == 0 ||
		!(Has_Usage(sceneDesc.usage, TextureUsage::ColorTarget) && Has_Usage(sceneDesc.usage, TextureUsage::CopySource)) ||
		(sceneDesc.format != PixelFormat::BGRA8 && sceneDesc.format != PixelFormat::RGBA8) ||
		(static_cast<bool>(sceneDepth) != (depthFormat != PixelFormat::Undefined)) ||
		(sceneDepth && !Format_Info(depthFormat).depth) ||
		fans.size() > maxBytes / sizeof(SmudgeLayerFan) || fans.size() > maxBytes / sizeof(fanIndices))
	{
		error = "Invalid single-sample scene target or smudge fan count";
		return false;
	}
	if (m_pipeline && (m_colorFormat != sceneDesc.format || m_depthFormat != depthFormat))
	{
		error = "Smudge target formats changed";
		return false;
	}
	if (m_backdrop.value == sceneColor.value)
	{
		error = "Smudge backdrop must be distinct from scene color";
		return false;
	}
	if ((!m_pipeline && !Create_Pipeline(sceneDesc.format, depthFormat, error)) || !Prepare_Backdrop(sceneDesc, error))
		return false;

	const auto vertices = m_device.Allocate_Transient(BufferUsage::Vertex, static_cast<std::uint32_t>(fans.size_bytes()));
	const auto indexCount = static_cast<std::uint32_t>(fans.size() * fanIndices.size());
	const auto indices = m_device.Allocate_Transient(BufferUsage::Index, indexCount * sizeof(std::uint32_t));
	if (!vertices || !indices)
	{
		error = "Could not allocate the smudge geometry in the current frame";
		return false;
	}
	std::memcpy(vertices.cpu, fans.data(), fans.size_bytes());
	auto *out = static_cast<std::uint32_t *>(indices.cpu);
	for (std::uint32_t fan = 0; fan < fans.size(); ++fan)
		for (const auto index : fanIndices)
			*out++ = fan * fans[fan].size() + index;

	const TextureRegion region{.width = m_backdropDesc.width, .height = m_backdropDesc.height};
	m_device.Copy_Texture(sceneColor, region, m_backdrop, region);
	PassDesc pass;
	pass.label = "smudge refraction";
	pass.colorCount = 1;
	pass.color[0].texture = sceneColor;
	pass.color[0].load = LoadAction::Load;
	if (sceneDepth)
	{
		pass.depth.texture = sceneDepth;
		pass.depth.readOnly = true;
	}
	m_device.Begin_Pass(pass);
	m_device.Set_Pipeline(m_pipeline);
	m_device.Set_Viewport({0.0f, 0.0f, float(region.width), float(region.height), 0.0f, 1.0f});
	m_device.Set_Scissor({0, 0, region.width, region.height});
	const TextureBinding backdrop{m_backdrop, m_sampler};
	const VertexBufferBinding vertexBuffer{vertices.buffer, vertices.offset};
	m_device.Set_Textures(ShaderStage::Pixel, 0, &backdrop, 1);
	m_device.Set_Vertex_Buffers(0, &vertexBuffer, 1);
	m_device.Set_Index_Buffer(indices.buffer, indices.offset, IndexFormat::UInt32);
	m_device.Draw_Indexed({indexCount});
	m_device.End_Pass();
	return true;
}

}
