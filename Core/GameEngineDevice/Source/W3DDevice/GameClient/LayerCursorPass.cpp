#include "LayerCursorPass.h"

#include "RetailShader/Spirv.h"

#include <array>
#include <cstring>
#include <limits>
#include <utility>

namespace RetailFX
{

LayerCursorImage::LayerCursorImage(std::uint32_t width, std::uint32_t height, std::vector<std::uint8_t> bgra)
	: width(width), height(height), bgra(std::move(bgra))
{}

LayerCursorMailbox::~LayerCursorMailbox()
{
	delete m_pending.exchange(nullptr, std::memory_order_acq_rel);
}

void LayerCursorMailbox::Publish(LayerCursorState state)
{
	const auto *next = new const LayerCursorState(std::move(state));
	delete m_pending.exchange(next, std::memory_order_acq_rel);
}

std::unique_ptr<const LayerCursorState> LayerCursorMailbox::Take_Latest()
{
	return std::unique_ptr<const LayerCursorState>(m_pending.exchange(nullptr, std::memory_order_acq_rel));
}

namespace
{
using namespace Render;

constexpr const char *vertexSource = R"(#version 450
layout(std140, set = 0, binding = 0) uniform Cursor { vec4 bounds; } cursor;
layout(location = 0) out vec2 uv;
void main()
{
	uv = vec2(float(gl_VertexIndex & 1), float(gl_VertexIndex >> 1));
	gl_Position = vec4(mix(cursor.bounds.xy, cursor.bounds.zw, uv), 0.0, 1.0);
}
)";

constexpr const char *pixelSource = R"(#version 450
layout(set = 0, binding = 2) uniform sampler2D cursorImage;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 colour;
void main()
{
	colour = texture(cursorImage, uv);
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
	desc.floatRegisters = pixel ? 0u : 1u;
	desc.textureSlotMask = pixel ? 1u : 0u;
	desc.label = pixel ? "cursor pixel" : "cursor vertex";
	return device.Create_Shader(desc, &error);
}
}

LayerCursorPass::LayerCursorPass(Render::Device &device, Render::PixelFormat targetFormat)
	: m_device(device), m_renderThread(std::this_thread::get_id()), m_targetFormat(targetFormat)
{}

LayerCursorPass::~LayerCursorPass()
{
	if (std::this_thread::get_id() != m_renderThread)
		return;
	if (m_texture)
		m_device.Release_Texture(m_texture);
	if (m_vertex)
		m_device.Release_Shader(m_vertex);
	if (m_pixel)
		m_device.Release_Shader(m_pixel);
}

bool LayerCursorPass::Create_Pipeline(std::string &error)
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
		error = "Could not create cursor sampler";
		return false;
	}
	PipelineDesc desc;
	desc.vertexShader = m_vertex;
	desc.pixelShader = m_pixel;
	desc.vertexLayout = m_device.Create_Vertex_Layout({});
	desc.topology = Topology::TriangleStrip;
	desc.raster.cull = CullMode::None;
	desc.depthStencil.depthTest = false;
	desc.depthStencil.depthWrite = false;
	desc.blend[0].enabled = true;
	desc.blend[0].sourceColor = BlendFactor::SourceAlpha;
	desc.blend[0].destinationColor = BlendFactor::InverseSourceAlpha;
	desc.blend[0].sourceAlpha = BlendFactor::One;
	desc.blend[0].destinationAlpha = BlendFactor::InverseSourceAlpha;
	desc.targets.colorCount = 1;
	desc.targets.color[0] = m_targetFormat;
	desc.label = "interface cursor";
	m_pipeline = m_device.Create_Pipeline(desc, &error);
	return static_cast<bool>(m_pipeline);
}

bool LayerCursorPass::Prepare_Before_Overlay(LayerCursorMailbox &mailbox, std::string &error)
{
	using namespace Render;
	error.clear();
	if (std::this_thread::get_id() != m_renderThread)
	{
		error = "Layer cursor preparation requires the render thread";
		return false;
	}
	if (auto next = mailbox.Take_Latest())
		m_snapshot = std::move(next);
	if (!m_snapshot || !m_snapshot->visible)
		return true;
	const auto &image = m_snapshot->image;
	constexpr auto pixelBytes = 4u;
	if (!image || image->width == 0 || image->height == 0 ||
		image->width > std::numeric_limits<std::uint32_t>::max() / pixelBytes)
	{
		error = "Invalid BGRA cursor frame";
		return false;
	}
	const std::uint32_t rowBytes = image->width * pixelBytes;
	if (image->height > image->bgra.size() / rowBytes || image->bgra.size() != std::size_t(rowBytes) * image->height)
	{
		error = "Invalid BGRA cursor frame bytes";
		return false;
	}
	if (!m_pipeline && !Create_Pipeline(error))
		return false;
	if (m_texture && m_uploaded.lock() == image)
		return true;

	TextureDesc desc;
	desc.format = PixelFormat::BGRA8;
	desc.width = image->width;
	desc.height = image->height;
	desc.label = "interface cursor frame";
	const TextureId next = m_device.Create_Texture(desc);
	if (!next)
	{
		error = "Could not allocate cursor frame texture";
		return false;
	}
	m_device.Upload_Texture(next, {.width = desc.width, .height = desc.height}, image->bgra.data(), rowBytes, 0);
	if (m_texture)
		m_device.Release_Texture(m_texture);
	m_texture = next;
	m_uploaded = image;
	return true;
}

bool LayerCursorPass::Prepare_Geometry(std::uint32_t drawableWidth, std::uint32_t drawableHeight, std::string &error)
{
	using namespace Render;
	m_bounds = {};
	error.clear();
	if (std::this_thread::get_id() != m_renderThread)
	{
		error = "Layer cursor drawing requires the render thread";
		return false;
	}
	if (!m_snapshot || !m_snapshot->visible)
		return true;
	if (!drawableWidth || !drawableHeight || !m_pipeline || !m_texture || m_uploaded.lock() != m_snapshot->image)
	{
		error = "Cursor overlay requires a prepared frame and drawable extent";
		return false;
	}

	const auto &state = *m_snapshot;
	const float left = static_cast<float>(std::int64_t(state.x) - state.hotspotX) - ViewportPixelCenterShift;
	const float top = static_cast<float>(std::int64_t(state.y) - state.hotspotY) - ViewportPixelCenterShift;
	const auto clipX = [drawableWidth](float x) { return 2.0f * x / drawableWidth - 1.0f; };
	const auto clipY = [drawableHeight](float y) { return 1.0f - 2.0f * y / drawableHeight; };
	const std::array bounds{clipX(left), clipY(top), clipX(left + state.image->width), clipY(top + state.image->height)};
	const auto block = m_device.Allocate_Transient(BufferUsage::Uniform, sizeof(bounds));
	if (!block)
	{
		error = "Could not allocate cursor overlay coordinates in the current frame";
		return false;
	}
	std::memcpy(block.cpu, bounds.data(), sizeof(bounds));
	m_bounds = {block.buffer, block.offset, sizeof(bounds)};
	return true;
}

void LayerCursorPass::Draw_Prepared(std::uint32_t drawableWidth, std::uint32_t drawableHeight)
{
	using namespace Render;
	if (!m_bounds.buffer)
		return;
	m_device.Set_Pipeline(m_pipeline);
	m_device.Set_Viewport({0.0f, 0.0f, static_cast<float>(drawableWidth), static_cast<float>(drawableHeight), 0.0f, 1.0f});
	m_device.Set_Uniforms(ShaderStage::Vertex, m_bounds);
	const TextureBinding image{m_texture, m_sampler};
	m_device.Set_Textures(ShaderStage::Pixel, 0, &image, 1);
	m_device.Draw({4});
}

bool LayerCursorPass::Draw_In_Overlay(std::uint32_t drawableWidth, std::uint32_t drawableHeight, std::string &error)
{
	if (!Prepare_Geometry(drawableWidth, drawableHeight, error))
		return false;
	Draw_Prepared(drawableWidth, drawableHeight);
	return true;
}

}
