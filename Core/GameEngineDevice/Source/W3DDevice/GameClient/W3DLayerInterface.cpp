#include "W3DLayerInterface.h"

#include "LayerGlyphPage.h"
#include "LayerUiBatch.h"
#include "W3DDevice/GameClient/W3DLayerTextures.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/surfaceclass.h"
#include "WW3D2/texture.h"
#include "WWLib/ref_ptr.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <optional>
#include <unordered_map>

namespace
{

using namespace RetailFX;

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
	Render::SamplerDesc sampler;
};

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
	std::unique_ptr<LayerUiBatchPass> renderer;
	unsigned frame = 0;
	int width = 0;
	int height = 0;
	std::string failure;
	bool pending = false;
};

W3DLayerInterface::W3DLayerInterface() : Data(std::make_unique<State>()) {}

W3DLayerInterface::~W3DLayerInterface() = default;

void W3DLayerInterface::Begin_Capture(unsigned frame)
{
	Data->collected.clear();
	Data->prepared.clear();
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
	Data->pending = true;
}

void W3DLayerInterface::Record_Batch(const Render2DBatchView &view)
{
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
	capture.batch.shade = view.grayscale ? LayerUiShade::Grayscale :
		shader.Get_Texturing() == ShaderClass::TEXTURING_ENABLE ? LayerUiShade::Textured : LayerUiShade::Diffuse;
	if (capture.batch.shade != LayerUiShade::Diffuse)
	{
		const auto sampler = Capture_Sampler();
		if (!view.texture || (!sampler && Data->glyphs.find(view.texture) == Data->glyphs.end()))
		{
			Data->failure = "unsupported Render2D texture or sampler state";
			return;
		}
		capture.texture = view.texture;
		if (sampler)
			capture.sampler = *sampler;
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
		if (entry.texture)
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
			entry.batch.resolvePreparedTexture = [texture] { return texture; };
		}
		LayerUiPreparedBatch batch;
		if (!Data->renderer->Prepare(entry.batch, batch, Data->failure))
			return refuse("could not prepare a Render2D batch");
		Data->prepared.push_back(batch);
	}
	return true;
}

void W3DLayerInterface::Draw(Render::Device &, const Render::TargetFormats &, int width, int height)
{
	for (const auto &batch : Data->prepared)
		Data->renderer->Draw_Prepared(batch, width, height);
	std::fprintf(stderr, "TEST layer-interface frame=%u batches=%zu\n", Data->frame, Data->prepared.size());
	std::fflush(stderr);
}
