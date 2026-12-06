#include "RetailWaterReflectionPass.h"

#include "RetailShader/Spirv.h"

#include <cmath>
#include <cstring>

namespace RetailFX
{

namespace
{
using namespace Render;

struct ReflectionUniforms
{
	std::array<float, 4> clipBounds;
	std::array<float, 4> inverseTargetSize;
};

constexpr const char *vertexSource = R"(#version 450
layout(std140, set = 0, binding = 0) uniform Reflection
{
	vec4 clipBounds;
	vec4 inverseTargetSize;
} reflection;
layout(location = 0) out vec2 uv;
void main()
{
	vec2 corner = vec2(float(gl_VertexIndex & 1), float(gl_VertexIndex >> 1));
	vec2 clip = mix(reflection.clipBounds.xy, reflection.clipBounds.zw, corner);
	gl_Position = vec4(clip.x - reflection.inverseTargetSize.x, -clip.y + reflection.inverseTargetSize.y, 0.0, 1.0);
	uv = vec2(corner.x, 1.0 - corner.y);
}
)";

constexpr const char *pixelSource = R"(#version 450
layout(set = 0, binding = 2) uniform sampler2D reflectionImage;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 colour;
void main()
{
	colour = texture(reflectionImage, uv);
}
)";

ShaderId Create_Shader(Device &device, const char *source, ShaderStage stage, std::string &error)
{
	const bool pixel = stage == ShaderStage::Pixel;
	const auto words = RetailShader::spirvFromGlsl(source, pixel, error);
	if (!words)
		return {};
	ShaderDesc desc;
	desc.stage = stage;
	desc.spirv = words->data();
	desc.spirvWords = words->size();
	desc.floatRegisters = pixel ? 0u : sizeof(ReflectionUniforms) / 16;
	desc.textureSlotMask = pixel ? 1u : 0u;
	desc.label = pixel ? "water reflection copy pixel" : "water reflection copy vertex";
	return device.Create_Shader(desc, &error);
}
}

RetailWaterReflectionPass::RetailWaterReflectionPass(Render::Device &device) : m_device(device)
{
	m_targetDesc.format = Render::PixelFormat::BGRA8;
	m_targetDesc.usage = Render::TextureUsage::ColorTarget | Render::TextureUsage::Sampled | Render::TextureUsage::CopySource;
	m_targetDesc.label = "retail water reflection";
}

RetailWaterReflectionPass::~RetailWaterReflectionPass()
{
	if (m_target)
		m_device.Release_Texture(m_target);
	if (m_vertex)
		m_device.Release_Shader(m_vertex);
	if (m_pixel)
		m_device.Release_Shader(m_pixel);
}

bool RetailWaterReflectionPass::Create_Pipeline(std::string &error)
{
	if (!m_vertex)
		m_vertex = Create_Shader(m_device, vertexSource, Render::ShaderStage::Vertex, error);
	if (!m_vertex)
		return false;
	if (!m_pixel)
		m_pixel = Create_Shader(m_device, pixelSource, Render::ShaderStage::Pixel, error);
	if (!m_pixel)
		return false;
	Render::PipelineDesc desc;
	desc.vertexShader = m_vertex;
	desc.pixelShader = m_pixel;
	desc.vertexLayout = m_device.Create_Vertex_Layout({});
	desc.topology = Render::Topology::TriangleStrip;
	desc.raster.cull = Render::CullMode::None;
	desc.depthStencil.depthTest = false;
	desc.depthStencil.depthWrite = false;
	desc.targets.colorCount = 1;
	desc.targets.color[0] = m_targetDesc.format;
	desc.label = "water reflection copy";
	m_pipeline = m_device.Create_Pipeline(desc, &error);
	return static_cast<bool>(m_pipeline);
}

bool RetailWaterReflectionPass::Set_Target_Size(std::uint32_t width, std::uint32_t height)
{
	if (m_target && m_targetDesc.width == width && m_targetDesc.height == height)
		return true;
	Render::TextureDesc desc = m_targetDesc;
	desc.width = width;
	desc.height = height;
	const Render::TextureId target = m_device.Create_Texture(desc);
	if (!target)
		return false;
	if (m_target)
		m_device.Release_Texture(m_target);
	m_targetDesc = desc;
	m_target = target;
	return true;
}

Render::TextureId RetailWaterReflectionPass::Draw(Render::TextureId source, std::uint32_t width, std::uint32_t height,
	const std::array<float, 4> &clipBounds, std::string &error)
{
	error.clear();
	if (!source || source.value == m_target.value || width == 0 || height == 0 ||
		!(clipBounds[0] < clipBounds[2]) || !(clipBounds[1] < clipBounds[3]) ||
		!std::isfinite(clipBounds[0]) || !std::isfinite(clipBounds[1]) ||
		!std::isfinite(clipBounds[2]) || !std::isfinite(clipBounds[3]))
	{
		error = "Invalid reflection source, extent or clip bounds";
		return {};
	}
	if (!m_pipeline && !Create_Pipeline(error))
		return {};
	if (!m_sampler)
	{
		Render::SamplerDesc desc;
		desc.addressU = desc.addressV = Render::AddressMode::Clamp;
		desc.minFilter = desc.magFilter = Render::Filter::Linear;
		desc.mipFilter = Render::MipFilter::None;
		m_sampler = m_device.Create_Sampler(desc);
	}
	if (!m_sampler || !Set_Target_Size(width, height))
	{
		error = "Could not create water reflection sampler or target";
		return {};
	}
	const auto uniform = m_device.Allocate_Transient(Render::BufferUsage::Uniform, sizeof(ReflectionUniforms));
	if (!uniform)
	{
		error = "Could not allocate water reflection uniforms in the current frame";
		return {};
	}
	m_clipBounds = clipBounds;
	const ReflectionUniforms constants{m_clipBounds, {1.0f / m_targetDesc.width, 1.0f / m_targetDesc.height, 0.0f, 0.0f}};
	std::memcpy(uniform.cpu, &constants, sizeof(constants));

	Render::PassDesc pass;
	pass.label = "water reflection copy";
	pass.colorCount = 1;
	pass.color[0].texture = m_target;
	pass.color[0].load = Render::LoadAction::Clear;
	for (float &channel : pass.color[0].clearColor)
		channel = 1.0f;
	m_device.Begin_Pass(pass);
	m_device.Set_Pipeline(m_pipeline);
	m_device.Set_Viewport({0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height), 0.0f, 1.0f});
	m_device.Set_Uniforms(Render::ShaderStage::Vertex, {uniform.buffer, uniform.offset, sizeof(constants)});
	const Render::TextureBinding binding{source, m_sampler};
	if (!m_device.Set_Textures(Render::ShaderStage::Pixel, 0, &binding, 1))
	{
		m_device.End_Pass();
		error = "Water reflection source binding failed";
		return {};
	}
	m_device.Draw({4});
	m_device.End_Pass();
	return m_target;
}

Render::ColorAttachment Make_Scene_Color_Attachment(Render::TextureId color, Render::TextureId resolved, float clearAlpha)
{
	Render::ColorAttachment attachment;
	attachment.texture = color;
	attachment.load = Render::LoadAction::Clear;
	attachment.clearColor[3] = clearAlpha;
	if (resolved)
	{
		attachment.store = Render::StoreAction::DontCare;
		attachment.resolveTarget = resolved;
	}
	return attachment;
}

namespace
{
struct OverlayVertexUniforms
{
	std::array<float, 16> view;
	std::array<float, 16> projection;
	std::array<float, 16> viewToTexture;
};

struct OverlayPixelUniforms
{
	std::array<float, 4> strength;
};

constexpr const char *overlayVertexSource = R"(#version 450
layout(std140, set = 0, binding = 0) uniform OverlayVertex
{
	mat4 view;
	mat4 projection;
	mat4 viewToTexture;
} u;
layout(location = 0) in vec3 inPos;
layout(location = 0) out vec4 outTex;
void main()
{
	vec4 viewPos = u.view * vec4(inPos, 1.0);
	gl_Position = u.projection * viewPos;
	vec4 tc = u.viewToTexture * viewPos;
	outTex = vec4(tc.x, tc.y, 0.0, tc.z);
}
)";

constexpr const char *overlayPixelSource = R"(#version 450
layout(std140, set = 0, binding = 1) uniform OverlayPixel
{
	vec4 strength;
} u;
layout(set = 0, binding = 2) uniform sampler2D reflectionImage;
layout(location = 0) in vec4 inTex;
layout(location = 0) out vec4 colour;
void main()
{
	vec2 uv = inTex.w != 0.0 ? inTex.xy / inTex.w : inTex.xy;
	vec4 t0 = texture(reflectionImage, uv);
	float third = uintBitsToFloat(0x3eaaaaabu);
	float invLum = 1.0 - dot(t0.xyz, vec3(third));
	float doubled = invLum + invLum;
	float boosted = doubled + doubled;
	colour = vec4(1.0 - vec3(boosted) * u.strength.xyz, u.strength.w);
}
)";

Render::ShaderId Create_Overlay_Shader(Render::Device &device, const char *source, Render::ShaderStage stage, std::string &error)
{
	const bool pixel = stage == Render::ShaderStage::Pixel;
	const auto words = RetailShader::spirvFromGlsl(source, pixel, error);
	if (!words)
		return {};
	Render::ShaderDesc desc;
	desc.stage = stage;
	desc.spirv = words->data();
	desc.spirvWords = words->size();
	desc.floatRegisters = pixel ? sizeof(OverlayPixelUniforms) / 16 : sizeof(OverlayVertexUniforms) / 16;
	desc.textureSlotMask = pixel ? 1u : 0u;
	desc.label = pixel ? "water reflection overlay pixel" : "water reflection overlay vertex";
	return device.Create_Shader(desc, &error);
}
}

RetailWaterReflectionOverlay::RetailWaterReflectionOverlay(Render::Device &device) : m_device(device)
{
}

RetailWaterReflectionOverlay::~RetailWaterReflectionOverlay()
{
	if (m_vertex)
		m_device.Release_Shader(m_vertex);
	if (m_pixel)
		m_device.Release_Shader(m_pixel);
}

bool RetailWaterReflectionOverlay::Ensure_Pipeline(const Render::TargetFormats &formats, std::string &error)
{
	const bool sameFormats = m_pipeline && m_formats.colorCount == formats.colorCount &&
		m_formats.color[0] == formats.color[0] && m_formats.depth == formats.depth &&
		m_formats.samples == formats.samples;
	if (sameFormats)
		return true;
	if (!m_vertex)
		m_vertex = Create_Overlay_Shader(m_device, overlayVertexSource, Render::ShaderStage::Vertex, error);
	if (!m_vertex)
		return false;
	if (!m_pixel)
		m_pixel = Create_Overlay_Shader(m_device, overlayPixelSource, Render::ShaderStage::Pixel, error);
	if (!m_pixel)
		return false;
	if (!m_sampler)
	{
		Render::SamplerDesc sampler;
		sampler.minFilter = Render::Filter::Linear;
		sampler.magFilter = Render::Filter::Linear;
		sampler.mipFilter = Render::MipFilter::None;
		sampler.addressU = Render::AddressMode::Clamp;
		sampler.addressV = Render::AddressMode::Clamp;
		sampler.maxLod = 0.0f;
		m_sampler = m_device.Create_Sampler(sampler);
		if (!m_sampler)
		{
			error = "Could not create water reflection overlay sampler";
			return false;
		}
	}
	Render::VertexLayoutDesc layout;
	layout.attributeCount = 1;
	layout.attributes[0] = {0, 0, 0, Render::AttributeFormat::Float3};
	layout.streamCount = 1;
	layout.streams[0].stride = sizeof(std::array<float, 3>);
	Render::PipelineDesc desc;
	desc.vertexShader = m_vertex;
	desc.pixelShader = m_pixel;
	desc.topology = Render::Topology::TriangleList;
	desc.vertexLayout = m_device.Create_Vertex_Layout(layout);
	desc.raster.cull = Render::CullMode::None;
	desc.raster.frontFace = Render::FrontFace::Clockwise;
	desc.depthStencil.depthTest = formats.depth != Render::PixelFormat::Undefined;
	desc.depthStencil.depthWrite = false;
	desc.depthStencil.depthCompare = Render::CompareFunction::LessEqual;
	desc.blend[0].enabled = true;
	desc.blend[0].sourceColor = Render::BlendFactor::Zero;
	desc.blend[0].destinationColor = Render::BlendFactor::SourceColor;
	desc.blend[0].colorOperation = Render::BlendOperation::Add;
	desc.blend[0].sourceAlpha = Render::BlendFactor::Zero;
	desc.blend[0].destinationAlpha = Render::BlendFactor::SourceColor;
	desc.blend[0].alphaOperation = Render::BlendOperation::Add;
	desc.blend[0].writeMask = Render::ColorWriteRed | Render::ColorWriteGreen | Render::ColorWriteBlue;
	desc.targets = formats;
	desc.label = "water reflection overlay";
	m_pipeline = m_device.Create_Pipeline(desc, &error);
	if (!m_pipeline)
		return false;
	m_formats = formats;
	return true;
}

bool RetailWaterReflectionOverlay::Draw(const ReflectionOverlayDraw &draw, std::string &error)
{
	if (!draw.reflection || draw.positions.empty() || draw.indices.empty() || draw.indices.size() % 3 != 0)
	{
		error = "Invalid water reflection overlay inputs";
		return false;
	}
	if (!Ensure_Pipeline(draw.formats, error))
		return false;
	const std::size_t vbBytes = draw.positions.size() * sizeof(std::array<float, 3>);
	const std::size_t ibBytes = draw.indices.size() * sizeof(std::uint16_t);
	const auto vb = m_device.Allocate_Transient(Render::BufferUsage::Vertex, vbBytes);
	const auto ib = m_device.Allocate_Transient(Render::BufferUsage::Index, ibBytes);
	const auto vsUbo = m_device.Allocate_Transient(Render::BufferUsage::Uniform, sizeof(OverlayVertexUniforms));
	const auto psUbo = m_device.Allocate_Transient(Render::BufferUsage::Uniform, sizeof(OverlayPixelUniforms));
	if (!vb || !ib || !vsUbo || !psUbo)
	{
		error = "Could not allocate transient buffers for water reflection overlay";
		return false;
	}
	std::memcpy(vb.cpu, draw.positions.data(), vbBytes);
	std::memcpy(ib.cpu, draw.indices.data(), ibBytes);
	const OverlayVertexUniforms vsData{draw.view, draw.projection, draw.viewToTexture};
	const OverlayPixelUniforms psData{draw.strength};
	std::memcpy(vsUbo.cpu, &vsData, sizeof(vsData));
	std::memcpy(psUbo.cpu, &psData, sizeof(psData));

	m_device.Set_Pipeline(m_pipeline);
	m_device.Set_Viewport(draw.viewport);
	m_device.Set_Scissor(draw.scissor);
	const Render::VertexBufferBinding vertexBuffer{vb.buffer, vb.offset};
	const Render::TextureBinding reflectionBinding{draw.reflection, m_sampler};
	m_device.Set_Vertex_Buffers(0, &vertexBuffer, 1);
	m_device.Set_Index_Buffer(ib.buffer, ib.offset, Render::IndexFormat::UInt16);
	m_device.Set_Uniforms(Render::ShaderStage::Vertex, {vsUbo.buffer, vsUbo.offset, static_cast<std::uint32_t>(sizeof(vsData))});
	m_device.Set_Uniforms(Render::ShaderStage::Pixel, {psUbo.buffer, psUbo.offset, static_cast<std::uint32_t>(sizeof(psData))});
	m_device.Set_Textures(Render::ShaderStage::Pixel, 0, &reflectionBinding, 1);
	m_device.Draw_Indexed({static_cast<std::uint32_t>(draw.indices.size()), 0, 0});
	return true;
}

}
