#include "W3DLayerInterface.h"

#include "GameClient/Mouse.h"
#include "LayerCursorPass.h"
#include "LayerGlyphPage.h"
#include "LayerRadarTextures.h"
#include "LayerUiBatch.h"
#include "LayerVideoFrame.h"
#include "W3DDevice/Common/W3DRadar.h"
#include "W3DDevice/GameClient/W3DLayerTextures.h"
#include "W3DDevice/GameClient/W3DVideoBuffer.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/surfaceclass.h"
#include "WW3D2/texture.h"
#include "WWLib/ref_ptr.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <optional>
#include <unordered_map>

namespace
{

using namespace RetailFX;

bool Layer_Test_Logging_Enabled()
{
	static const bool enabled = std::getenv("GENERALSX_TEST_RENDER_TIME") != nullptr ||
		std::getenv("GENERALSX_TEST_COMMANDS") != nullptr ||
		std::getenv("GENERALSX_LAYER_TEST_LOG") != nullptr;
	return enabled;
}

Render::CullMode Cull_From_Shader(const ShaderClass &shader)
{
	if (shader.Get_Cull_Mode() == ShaderClass::CULL_MODE_DISABLE)
		return Render::CullMode::None;
	return ShaderClass::Is_Backface_Culling_Inverted()
		? Render::CullMode::Back
		: Render::CullMode::Front;
}

std::optional<LayerUiBlend> Blend_For(const ShaderClass &shader)
{
	const auto source = shader.Get_Src_Blend_Func();
	const auto destination = shader.Get_Dst_Blend_Func();
	if (source == ShaderClass::SRCBLEND_SRC_ALPHA && destination == ShaderClass::DSTBLEND_ONE_MINUS_SRC_ALPHA)
		return LayerUiBlend::Alpha;
	if (source == ShaderClass::SRCBLEND_ONE && destination == ShaderClass::DSTBLEND_ZERO)
		return LayerUiBlend::Solid;
	if (source == ShaderClass::SRCBLEND_ONE && destination == ShaderClass::DSTBLEND_ONE)
		return LayerUiBlend::Additive;
	if (source == ShaderClass::SRCBLEND_ZERO && destination == ShaderClass::DSTBLEND_SRC_COLOR)
		return LayerUiBlend::Multiply;
	return std::nullopt;
}

std::optional<Render::AddressMode> Address_For(unsigned value)
{
	switch (value)
	{
	case D3DTADDRESS_WRAP: return Render::AddressMode::Wrap;
	case D3DTADDRESS_MIRROR: return Render::AddressMode::Mirror;
	case D3DTADDRESS_CLAMP: return Render::AddressMode::Clamp;
	case D3DTADDRESS_BORDER: return Render::AddressMode::Border;
	case D3DTADDRESS_MIRRORONCE: return Render::AddressMode::MirrorOnce;
	default: return std::nullopt;
	}
}

std::optional<Render::Filter> Filter_For(unsigned value)
{
	switch (value)
	{
	case D3DTEXF_POINT: return Render::Filter::Nearest;
	case D3DTEXF_LINEAR: return Render::Filter::Linear;
	case D3DTEXF_ANISOTROPIC: return Render::Filter::Anisotropic;
	default: return std::nullopt;
	}
}

std::optional<Render::SamplerDesc> Capture_Sampler()
{
	using namespace Render;
	const auto state = [](D3DTEXTURESTAGESTATETYPE key) { return DX8Wrapper::Get_DX8_Texture_Stage_State(0, key); };
	const auto u = Address_For(state(D3DTSS_ADDRESSU));
	const auto v = Address_For(state(D3DTSS_ADDRESSV));
	const auto min = Filter_For(state(D3DTSS_MINFILTER));
	const auto mag = Filter_For(state(D3DTSS_MAGFILTER));
	if (!u || !v || !min || !mag)
		return std::nullopt;
	SamplerDesc desc;
	desc.addressU = *u;
	desc.addressV = *v;
	desc.minFilter = *min;
	desc.magFilter = *mag;
	switch (state(D3DTSS_MIPFILTER))
	{
	case D3DTEXF_NONE: desc.mipFilter = MipFilter::None; break;
	case D3DTEXF_POINT: desc.mipFilter = MipFilter::Nearest; break;
	case D3DTEXF_LINEAR: desc.mipFilter = MipFilter::Linear; break;
	default: return std::nullopt;
	}
	const auto maximumLevel = state(D3DTSS_MAXMIPLEVEL);
	if (maximumLevel != std::numeric_limits<unsigned>::max())
		desc.minLod = static_cast<float>(maximumLevel);
	const auto bias = state(D3DTSS_MIPMAPLODBIAS);
	if (bias != std::numeric_limits<unsigned>::max())
	{
		static_assert(sizeof(bias) == sizeof(desc.mipLodBias));
		std::memcpy(&desc.mipLodBias, &bias, sizeof(bias));
		if (!std::isfinite(desc.mipLodBias))
			return std::nullopt;
	}
	if (*min == Filter::Anisotropic || *mag == Filter::Anisotropic)
		desc.maxAnisotropy = std::max(1u, state(D3DTSS_MAXANISOTROPY));
	if (*u == AddressMode::Border || *v == AddressMode::Border)
	{
		switch (state(D3DTSS_BORDERCOLOR))
		{
		case 0xff000000: desc.border = BorderColor::OpaqueBlack; break;
		case 0xffffffff: desc.border = BorderColor::OpaqueWhite; break;
		case 0: desc.border = BorderColor::TransparentBlack; break;
		default: return std::nullopt;
		}
	}
	return desc;
}

struct CapturedBatch
{
	LayerUiBatch batch;
	RefCountPtr<TextureClass> texture;
	std::shared_ptr<const W3DVideoFrameData> video;
	RadarLayer radarLayer = RadarLayer::Count;
	Render::SamplerDesc sampler;
	bool hasSampler = false;
};

std::optional<VideoPixelFormat> Video_Format(VideoBuffer::Type type)
{
	switch (type)
	{
	case VideoBuffer::TYPE_A8R8G8B8: return VideoPixelFormat::Bgra;
	case VideoBuffer::TYPE_X8R8G8B8: return VideoPixelFormat::Bgrx;
	case VideoBuffer::TYPE_R5G6B5: return VideoPixelFormat::R5G6B5;
	case VideoBuffer::TYPE_X1R5G5B5: return VideoPixelFormat::X1R5G5B5;
	case VideoBuffer::TYPE_R8G8B8:
#ifdef RTS_HAS_FFMPEG
		return VideoPixelFormat::Rgb24;
#else
		return VideoPixelFormat::Bgr24;
#endif
	default: return std::nullopt;
	}
}

struct CapturedGlyphPage
{
	RefCountPtr<TextureClass> texture;
	std::vector<std::uint8_t> pixels;
	std::uint32_t width = 0;
	std::uint32_t height = 0;
	std::unique_ptr<LayerGlyphPage> page;
};

}

struct W3DLayerInterface::State
{
	std::vector<CapturedBatch> collected;
	std::vector<LayerUiPreparedBatch> prepared;
	std::unordered_map<TextureClass *, CapturedGlyphPage> glyphs;
	std::unordered_map<TextureClass *, std::shared_ptr<const W3DVideoFrameData>> videoSources;
	std::unordered_map<const W3DVideoFrameData *, std::unique_ptr<LayerVideoFrame>> videoPrepared;
	std::unique_ptr<LayerUiBatchPass> renderer;
	std::unique_ptr<LayerUiBatchPass> overlayRenderer;
	Render::TargetFormats overlayTargets;
	Render::Device *overlayDevice = nullptr;
	W3DLayerTextures *overlayMirrors = nullptr;
	unsigned overlayFrame = 0;
	bool overlayActive = false;
	W3DRadar *radarOwner = nullptr;
	std::unique_ptr<LayerRadarTextures> radar;
	std::array<bool, static_cast<std::size_t>(RadarLayer::Count)> radarSeeded{};
	LayerCursorMailbox cursorMailbox;
	std::unique_ptr<LayerCursorPass> cursor;
	bool cursorCaptured = false;
	std::atomic<bool> cursorDrawn{false};
	unsigned frame = 0;
	int width = 0;
	int height = 0;
	std::string failure;
	bool pending = false;
};

W3DLayerInterface::W3DLayerInterface() : Data(std::make_unique<State>()) {}

W3DLayerInterface::~W3DLayerInterface() = default;

void W3DLayerInterface::Begin_Scene_Overlay(Render::Device &device, W3DLayerTextures &mirrors,
	const Render::TargetFormats &targets, unsigned frame)
{
	Data->overlayDevice = &device;
	Data->overlayMirrors = &mirrors;
	Data->overlayFrame = frame;
	if (!Data->overlayRenderer ||
		Data->overlayTargets.color[0] != targets.color[0] ||
		Data->overlayTargets.depth != targets.depth ||
		Data->overlayTargets.samples != targets.samples)
	{
		LayerUiPassOptions options;
		options.targets = targets;
		options.depthTest = true;
		options.writeMask = Render::ColorWriteRed | Render::ColorWriteGreen | Render::ColorWriteBlue;
		options.label = "overlay 2D batch";
		Data->overlayRenderer = std::make_unique<LayerUiBatchPass>(device, options);
		Data->overlayTargets = targets;
	}
	Data->overlayActive = true;
}

void W3DLayerInterface::End_Scene_Overlay()
{
	Data->overlayActive = false;
	Data->overlayDevice = nullptr;
	Data->overlayMirrors = nullptr;
}

void W3DLayerInterface::Begin_Capture(unsigned frame)
{
	Data->collected.clear();
	Data->prepared.clear();
	Data->videoPrepared.clear();
	Data->videoSources.clear();
	auto *radar = dynamic_cast<W3DRadar *>(TheRadar);
	if (Data->radarOwner != radar)
	{
		Data->radarOwner = radar;
		Data->radar.reset();
		Data->radarSeeded = {};
	}
	for (auto it = Data->glyphs.begin(); it != Data->glyphs.end();)
	{
		if (it->second.texture->Num_Refs() == 1)
			it = Data->glyphs.erase(it);
		else
			++it;
	}
	Data->frame = frame;
	Data->width = Data->height = 0;
	Data->failure.clear();
	Data->cursorDrawn.store(false, std::memory_order_release);
	Data->pending = true;
}

void W3DLayerInterface::Reset_Cursor_Capture()
{
	Data->cursorCaptured = false;
}

void W3DLayerInterface::Capture_Cursor(Mouse &mouse)
{
	LayerCursorState state;
	Data->cursorCaptured = mouse.Capture_Layer_Cursor(state);
	if (Data->cursorCaptured)
		Data->cursorMailbox.Publish(std::move(state));
}

bool W3DLayerInterface::Cursor_Drawn() const
{
	return Data->cursorDrawn.load(std::memory_order_acquire);
}

void W3DLayerInterface::Record_Batch(const Render2DBatchView &view)
{
	if (Data->overlayActive)
	{
		if (view.vertexCount <= 0 || view.indexCount <= 0 || view.width <= 0 || view.height <= 0)
			return;
		const auto &shader = view.shader;
		const auto blend = view.grayscale ? std::optional<LayerUiBlend>(LayerUiBlend::Solid) : Blend_For(shader);
		if (!blend || (!view.grayscale && (shader.Get_Depth_Mask() != ShaderClass::DEPTH_WRITE_DISABLE ||
			shader.Get_Alpha_Test() != ShaderClass::ALPHATEST_DISABLE || shader.Get_Fog_Func() != ShaderClass::FOG_DISABLE ||
			shader.Uses_Secondary_Gradient() || shader.Uses_Post_Detail_Texture())))
		{
			std::fprintf(stderr, "TEST layer-overlay-refusal frame=%u reason=unsupported Render2D shader state\n", Data->overlayFrame);
			std::fflush(stderr);
			return;
		}
		LayerUiBatch batch;
		batch.blend = *blend;
		batch.cull = view.grayscale ? Cull_From_Shader(ShaderClass::_PresetOpaqueShader) : Cull_From_Shader(shader);
		batch.shade = view.grayscale ? LayerUiShade::Grayscale :
			shader.Get_Texturing() == ShaderClass::TEXTURING_ENABLE ? LayerUiShade::Textured : LayerUiShade::Diffuse;
		if (batch.shade != LayerUiShade::Diffuse)
		{
			const auto sampler = Capture_Sampler();
			if (!view.texture || !sampler)
			{
				std::fprintf(stderr, "TEST layer-overlay-refusal frame=%u reason=unsupported Render2D texture or sampler state\n", Data->overlayFrame);
				std::fflush(stderr);
				return;
			}
			auto *legacyTexture = view.texture->Peek_D3D_Base_Texture();
			const auto texture = Data->overlayMirrors->Bind(legacyTexture);
			const auto *mirror = Data->overlayMirrors->Find(legacyTexture);
			if (!texture || !mirror || !Render::Supports_Texture_Filter(Data->overlayDevice->Caps(), mirror->plan.desc.format, *sampler))
			{
				std::fprintf(stderr, "TEST layer-overlay-refusal frame=%u reason=unavailable Render2D texture or filter\n", Data->overlayFrame);
				std::fflush(stderr);
				return;
			}
			batch.sampler = Data->overlayDevice->Create_Sampler(*sampler);
			batch.resolvePreparedTexture = [texture] { return texture; };
		}
		batch.vertices.reserve(view.vertexCount);
		for (int vertex = 0; vertex < view.vertexCount; ++vertex)
		{
			batch.vertices.push_back({{view.positions[vertex].X, view.positions[vertex].Y, view.depth},
				{view.uv[vertex].X, view.uv[vertex].Y}, static_cast<std::uint32_t>(view.colors[vertex])});
		}
		batch.indices.assign(view.indices, view.indices + view.indexCount);
		std::string error;
		if (!Data->overlayRenderer->Draw(batch, static_cast<std::uint32_t>(view.width), static_cast<std::uint32_t>(view.height), error))
		{
			std::fprintf(stderr, "TEST layer-overlay-refusal frame=%u reason=%s\n", Data->overlayFrame, error.c_str());
			std::fflush(stderr);
		}
		return;
	}
	if (!Data->pending || !Data->failure.empty())
		return;
	if (view.vertexCount <= 0 || view.indexCount <= 0 || view.width <= 0 || view.height <= 0 ||
		(Data->width && (view.width != Data->width || view.height != Data->height)))
	{
		Data->failure = "invalid Render2D batch extent";
		return;
	}
	Data->width = view.width;
	Data->height = view.height;
	const auto &shader = view.shader;
	const auto blend = view.grayscale ? std::optional<LayerUiBlend>(LayerUiBlend::Solid) : Blend_For(shader);
	if (!blend || (!view.grayscale && (shader.Get_Depth_Mask() != ShaderClass::DEPTH_WRITE_DISABLE ||
		shader.Get_Alpha_Test() != ShaderClass::ALPHATEST_DISABLE || shader.Get_Fog_Func() != ShaderClass::FOG_DISABLE ||
		shader.Uses_Secondary_Gradient() || shader.Uses_Post_Detail_Texture())))
	{
		Data->failure = "unsupported Render2D shader state";
		return;
	}
	CapturedBatch capture;
	capture.batch.blend = *blend;
	capture.batch.cull = view.grayscale ? Cull_From_Shader(ShaderClass::_PresetOpaqueShader) : Cull_From_Shader(shader);
	capture.batch.shade = view.grayscale ? LayerUiShade::Grayscale :
		shader.Get_Texturing() == ShaderClass::TEXTURING_ENABLE ? LayerUiShade::Textured : LayerUiShade::Diffuse;
	if (capture.batch.shade != LayerUiShade::Diffuse)
	{
		if (const auto found = Data->videoSources.find(view.texture); found != Data->videoSources.end())
			capture.video = found->second;
		if (view.texture && Data->radarOwner)
			capture.radarLayer = Data->radarOwner->Layer_Image(view.texture);
		const auto sampler = Capture_Sampler();
		if (!view.texture || (!sampler && !capture.video && capture.radarLayer == RadarLayer::Count &&
			Data->glyphs.find(view.texture) == Data->glyphs.end()))
		{
			Data->failure = "unsupported Render2D texture or sampler state";
			return;
		}
		capture.texture = view.texture;
		if (sampler)
		{
			capture.sampler = *sampler;
			capture.hasSampler = true;
		}
	}
	capture.batch.vertices.reserve(view.vertexCount);
	for (int vertex = 0; vertex < view.vertexCount; ++vertex)
	{
		capture.batch.vertices.push_back({{view.positions[vertex].X, view.positions[vertex].Y, view.depth},
			{view.uv[vertex].X, view.uv[vertex].Y}, static_cast<std::uint32_t>(view.colors[vertex])});
	}
	capture.batch.indices.assign(view.indices, view.indices + view.indexCount);
	Data->collected.push_back(std::move(capture));
}

void W3DLayerInterface::Record_Video_Source(TextureClass *texture, const std::shared_ptr<const W3DVideoFrameData> &frame)
{
	if (!Data->pending)
		return;
	if (texture && frame)
		Data->videoSources[texture] = frame;
	else if (Data->failure.empty())
		Data->failure = "video draw has no captured CPU frame";
}

void W3DLayerInterface::Record_Glyph_Page(TextureClass &texture, SurfaceClass &source)
{
	if (!Data->pending || !Data->failure.empty())
		return;
	SurfaceClass::SurfaceDescription desc{};
	source.Get_Description(desc);
	if (desc.Format != WW3D_FORMAT_A4R4G4B4 || !desc.Width || !desc.Height ||
		desc.Width > std::uint32_t(std::numeric_limits<int>::max()) / 2)
	{
		Data->failure = "invalid CPU glyph page";
		return;
	}
	int pitch = 0;
	const auto *pixels = static_cast<const std::uint8_t *>(source.Lock(&pitch));
	if (!pixels)
	{
		Data->failure = "could not lock the CPU glyph page";
		return;
	}
	const auto rowBytes = desc.Width * 2;
	if (pitch < int(rowBytes))
	{
		source.Unlock();
		Data->failure = "invalid CPU glyph page pitch";
		return;
	}
	CapturedGlyphPage glyph;
	glyph.texture = &texture;
	glyph.width = desc.Width;
	glyph.height = desc.Height;
	glyph.pixels.resize(std::size_t(rowBytes) * glyph.height);
	for (std::uint32_t row = 0; row < glyph.height; ++row)
		std::memcpy(glyph.pixels.data() + std::size_t(row) * rowBytes, pixels + std::size_t(row) * pitch, rowBytes);
	source.Unlock();
	Data->glyphs.insert_or_assign(&texture, std::move(glyph));
}

bool W3DLayerInterface::Prepare(Render::Device &device, W3DLayerTextures &mirrors)
{
	using namespace Render;
	if (!Data->pending)
		return false;
	Data->pending = false;
	auto refuse = [&](const char *fallback) {
		const auto *reason = Data->failure.empty() ? fallback : Data->failure.c_str();
		std::fprintf(stderr, "TEST layer-interface-refusal frame=%u reason=%s\n", Data->frame, reason);
		std::fflush(stderr);
		Data->prepared.clear();
		return false;
	};
	if (!Data->failure.empty())
		return refuse("Render2D capture failed");
	if (Data->collected.empty())
		return false;
	if (!Data->renderer)
		Data->renderer = std::make_unique<LayerUiBatchPass>(device, PixelFormat::BGRA8);
	Data->prepared.reserve(Data->collected.size());
	for (auto &entry : Data->collected)
	{
		TextureId texture;
		if (entry.video)
		{
			const auto &source = *entry.video;
			auto &prepared = Data->videoPrepared[&source];
			if (!prepared)
			{
				const auto format = Video_Format(source.format);
				if (!format)
					return refuse("unsupported CPU video format");
				auto video = std::make_unique<LayerVideoFrame>(device);
				if (!video->Publish(*format, source.width, source.height, source.storageWidth, source.storageHeight,
						source.pitch, source.pixels) || !video->Prepare_Before_Overlay(Data->failure))
					return refuse("could not prepare an interface video frame");
				prepared = std::move(video);
			}
			texture = prepared->Texture();
			entry.batch.sampler = prepared->Sampler();
		}
		else if (entry.radarLayer != RadarLayer::Count)
		{
			const auto layer = entry.radarLayer;
			auto &pixels = Data->radarOwner->Layer_Pixels(layer);
			if (!Data->radar)
				Data->radar = std::make_unique<LayerRadarTextures>(device);
			if (pixels.pixels.empty() || !Data->radar->Configure(layer, pixels.width, pixels.height, pixels.format))
				return refuse("unavailable CPU radar image");
			auto &seeded = Data->radarSeeded[static_cast<std::size_t>(layer)];
			if (!seeded)
				pixels.dirty.Mark_All();
			const auto bytes = Source_Bytes_Per_Element(pixels.format);
			for (const auto &region : pixels.dirty.Regions())
			{
				const auto offset = std::size_t(region.y) * pixels.pitch + region.x * bytes;
				if (!Data->radar->Write(layer, region, pixels.pitch, std::span(pixels.pixels).subspan(offset)))
					return refuse("invalid CPU radar dirty rectangle");
			}
			pixels.dirty.Clear();
			seeded = true;
			if (!Data->radar->Prepare_Source(layer, Data->failure))
				return refuse("could not prepare an interface radar image");
			texture = Data->radar->Texture(layer);
			entry.batch.sampler = entry.hasSampler ? device.Create_Sampler(entry.sampler) : Data->radar->Sampler();
		}
		else if (entry.texture)
		{
			const auto found = Data->glyphs.find(entry.texture.Peek());
			if (found != Data->glyphs.end())
			{
				auto &glyph = found->second;
				if (!glyph.page)
				{
					auto page = std::make_unique<LayerGlyphPage>(device);
					if (!page->Resize(glyph.width, glyph.height) ||
						!page->Write({.width = glyph.width, .height = glyph.height}, glyph.pixels, glyph.width * 2) ||
						!page->Prepare_Before_Overlay(Data->failure))
						return refuse("could not prepare a glyph page");
					glyph.page = std::move(page);
					glyph.pixels.clear();
				}
				texture = glyph.page->Texture();
				entry.batch.sampler = glyph.page->Sampler();
			}
			else
			{
				auto *legacyTexture = entry.texture->Peek_D3D_Base_Texture();
				texture = mirrors.Bind(legacyTexture);
				const auto *mirror = mirrors.Find(legacyTexture);
				if (!mirror || !Supports_Texture_Filter(device.Caps(), mirror->plan.desc.format, entry.sampler))
					return refuse("unavailable Render2D texture or filter");
				entry.batch.sampler = device.Create_Sampler(entry.sampler);
			}
		}
		if (entry.texture)
			entry.batch.resolvePreparedTexture = [texture] { return texture; };
		LayerUiPreparedBatch batch;
		if (!Data->renderer->Prepare(entry.batch, batch, Data->failure))
			return refuse("could not prepare a Render2D batch");
		Data->prepared.push_back(batch);
	}
	if (Data->cursorCaptured)
	{
		if (!Data->cursor)
			Data->cursor = std::make_unique<LayerCursorPass>(device, PixelFormat::BGRA8);
		if (!Data->cursor->Prepare_Before_Overlay(Data->cursorMailbox, Data->failure) ||
			!Data->cursor->Prepare_Geometry(Data->width, Data->height, Data->failure))
			return refuse("could not prepare an interface cursor");
	}
	return true;
}

void W3DLayerInterface::Draw(Render::Device &, const Render::TargetFormats &, int width, int height)
{
	for (const auto &batch : Data->prepared)
		Data->renderer->Draw_Prepared(batch, width, height);
	if (Data->cursorCaptured)
	{
		Data->cursor->Draw_Prepared(width, height);
		Data->cursorDrawn.store(true, std::memory_order_release);
	}
	if (Layer_Test_Logging_Enabled())
	{
		std::fprintf(stderr, "TEST layer-interface frame=%u batches=%zu\n", Data->frame, Data->prepared.size());
		std::fflush(stderr);
	}
}
