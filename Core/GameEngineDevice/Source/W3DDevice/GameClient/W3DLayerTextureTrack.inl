#pragma once

#include "W3DDevice/GameClient/W3DLayerTextureState.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace
{
const GUID MirrorTrackerGuid = {0x6f1d2a40, 0x8c3e, 0x4b57, {0x9a, 0x21, 0x5e, 0x7d, 0x30, 0xc4, 0x18, 0xb2}};

constexpr unsigned ShadowFloatFormat = 114;

Render::LegacyFormat Legacy_Format(unsigned format)
{
	switch (format)
	{
	case D3DFMT_R8G8B8: return Render::LegacyFormat::R8G8B8;
	case D3DFMT_A8R8G8B8: return Render::LegacyFormat::A8R8G8B8;
	case D3DFMT_X8R8G8B8: return Render::LegacyFormat::X8R8G8B8;
	case D3DFMT_R5G6B5: return Render::LegacyFormat::R5G6B5;
	case D3DFMT_X1R5G5B5: return Render::LegacyFormat::X1R5G5B5;
	case D3DFMT_A1R5G5B5: return Render::LegacyFormat::A1R5G5B5;
	case D3DFMT_A4R4G4B4: return Render::LegacyFormat::A4R4G4B4;
	case D3DFMT_R3G3B2: return Render::LegacyFormat::R3G3B2;
	case D3DFMT_A8: return Render::LegacyFormat::A8;
	case D3DFMT_A8R3G3B2: return Render::LegacyFormat::A8R3G3B2;
	case D3DFMT_X4R4G4B4: return Render::LegacyFormat::X4R4G4B4;
	case D3DFMT_A8P8: return Render::LegacyFormat::A8P8;
	case D3DFMT_P8: return Render::LegacyFormat::P8;
	case D3DFMT_L8: return Render::LegacyFormat::L8;
	case D3DFMT_A8L8: return Render::LegacyFormat::A8L8;
	case D3DFMT_A4L4: return Render::LegacyFormat::A4L4;
	case D3DFMT_V8U8: return Render::LegacyFormat::V8U8;
	case D3DFMT_L6V5U5: return Render::LegacyFormat::L6V5U5;
	case D3DFMT_X8L8V8U8: return Render::LegacyFormat::X8L8V8U8;
	case D3DFMT_DXT1: return Render::LegacyFormat::DXT1;
	case D3DFMT_DXT2: return Render::LegacyFormat::DXT2;
	case D3DFMT_DXT3: return Render::LegacyFormat::DXT3;
	case D3DFMT_DXT4: return Render::LegacyFormat::DXT4;
	case D3DFMT_DXT5: return Render::LegacyFormat::DXT5;
	case ShadowFloatFormat: return Render::LegacyFormat::R32Float;
	case D3DFMT_D16_LOCKABLE:
	case D3DFMT_D16: return Render::LegacyFormat::D16;
	case D3DFMT_D24S8: return Render::LegacyFormat::D24S8;
	case D3DFMT_D24X8: return Render::LegacyFormat::D24X8;
	case D3DFMT_D24X4S4: return Render::LegacyFormat::D24X4S4;
	case D3DFMT_D15S1: return Render::LegacyFormat::D15S1;
	case D3DFMT_D32: return Render::LegacyFormat::D32;
	default: return Render::LegacyFormat::Unknown;
	}
}

template <typename Desc>
void Describe_Level(const Desc &desc, Render::TextureRequest &request, unsigned &format, unsigned &usage, unsigned &pool)
{
	pool = desc.Pool;
	request.width = desc.Width;
	request.height = desc.Height;
	format = desc.Format;
	usage = desc.Usage;
}

template <typename Api>
bool Describe(typename Api::Base *texture, Render::TextureRequest &request, unsigned &pool)
{
	unsigned format = 0;
	unsigned usage = 0;
	switch (texture->GetType())
	{
	case D3DRTYPE_TEXTURE:
	{
		typename Api::SurfaceDesc desc{};
		if (FAILED(static_cast<typename Api::Flat *>(texture)->GetLevelDesc(0, &desc)))
			return false;
		request.kind = Render::TextureKind::Texture2D;
		Describe_Level(desc, request, format, usage, pool);
		break;
	}
	case D3DRTYPE_CUBETEXTURE:
	{
		typename Api::SurfaceDesc desc{};
		if (FAILED(static_cast<typename Api::Cube *>(texture)->GetLevelDesc(0, &desc)))
			return false;
		request.kind = Render::TextureKind::Cube;
		Describe_Level(desc, request, format, usage, pool);
		break;
	}
	case D3DRTYPE_VOLUMETEXTURE:
	{
		typename Api::VolumeDesc desc{};
		if (FAILED(static_cast<typename Api::Box *>(texture)->GetLevelDesc(0, &desc)))
			return false;
		request.kind = Render::TextureKind::Volume;
		Describe_Level(desc, request, format, usage, pool);
		request.depth = desc.Depth;
		break;
	}
	default:
		return false;
	}
	request.requestedLevels = texture->GetLevelCount();
	request.legacyFormat = Legacy_Format(format);
	if (usage & D3DUSAGE_RENDERTARGET)
		request.role = Render::TextureRole::RenderTarget;
	else if (usage & D3DUSAGE_DEPTHSTENCIL)
		request.role = Render::TextureRole::DepthTarget;
	else
		request.role = Render::TextureRole::Sampled;
	request.copySource = request.role == Render::TextureRole::RenderTarget;
	request.copyDestination = true;
	return true;
}

class MirrorTracker final : public IUnknown
{
public:
	MirrorTracker(std::shared_ptr<W3DLayerTextureState> state, const void *texture)
		: Shared(std::move(state)), Texture(texture)
	{
	}

	virtual ~MirrorTracker() = default;

	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void **object) override
	{
		if (object != nullptr)
			*object = nullptr;
		return E_NOINTERFACE;
	}

	ULONG STDMETHODCALLTYPE AddRef() override { return ++References; }

	ULONG STDMETHODCALLTYPE Release() override
	{
		const ULONG left = --References;
		if (left == 0)
		{
			Shared->Forget(Texture);
			delete this;
		}
		return left;
	}

private:
	std::shared_ptr<W3DLayerTextureState> Shared;
	const void *Texture;
	ULONG References = 1;
};

template <typename Api>
void Track(const std::shared_ptr<W3DLayerTextureState> &state, typename Api::Base *texture, bool effectTexture)
{
	if (state->device == nullptr || texture == nullptr || state->mirrors.count(texture) != 0)
		return;
	Render::TextureRequest request;
	unsigned pool = 0;
	if (!Describe<Api>(texture, request, pool))
	{
		state->Refuse(request, "undescribed");
		return;
	}
	W3DLayerTextureMirror mirror;
	mirror.effectTexture = effectTexture;
	mirror.pool = pool;
	if (!state->Add(texture, request, mirror))
		return;
	auto *tracker = new MirrorTracker(state, texture);
	const bool attached = SUCCEEDED(texture->SetPrivateData(MirrorTrackerGuid, tracker, sizeof(IUnknown *), D3DSPD_IUNKNOWN));
	tracker->Release();
	if (!attached)
	{
		state->Forget(texture);
		state->Refuse(request, "no private data");
	}
}

template <typename Api>
bool Lock_Level(typename Api::Base *texture, Render::TextureKind kind, const Render::TextureRegion &region,
	const void *&bits, std::uint32_t &rowPitch, std::uint32_t &slicePitch)
{
	if (kind == Render::TextureKind::Volume)
	{
		D3DBOX box{region.x, region.y, region.x + region.width, region.y + region.height, region.z, region.z + region.depth};
		D3DLOCKED_BOX locked{};
		if (FAILED(static_cast<typename Api::Box *>(texture)->LockBox(region.level, &locked, &box, D3DLOCK_READONLY)))
			return false;
		bits = locked.pBits;
		rowPitch = static_cast<std::uint32_t>(locked.RowPitch);
		slicePitch = static_cast<std::uint32_t>(locked.SlicePitch);
		return true;
	}
	RECT rect{LONG(region.x), LONG(region.y), LONG(region.x + region.width), LONG(region.y + region.height)};
	D3DLOCKED_RECT locked{};
	const HRESULT result = kind == Render::TextureKind::Cube
		? static_cast<typename Api::Cube *>(texture)->LockRect(static_cast<D3DCUBEMAP_FACES>(region.slice), region.level,
			&locked, &rect, D3DLOCK_READONLY)
		: static_cast<typename Api::Flat *>(texture)->LockRect(region.level, &locked, &rect, D3DLOCK_READONLY);
	if (FAILED(result))
		return false;
	bits = locked.pBits;
	rowPitch = static_cast<std::uint32_t>(locked.Pitch);
	slicePitch = 0;
	return true;
}

template <typename Api>
void Unlock_Level(typename Api::Base *texture, Render::TextureKind kind, const Render::TextureRegion &region)
{
	if (kind == Render::TextureKind::Volume)
		static_cast<typename Api::Box *>(texture)->UnlockBox(region.level);
	else if (kind == Render::TextureKind::Cube)
		static_cast<typename Api::Cube *>(texture)->UnlockRect(static_cast<D3DCUBEMAP_FACES>(region.slice), region.level);
	else
		static_cast<typename Api::Flat *>(texture)->UnlockRect(region.level);
}

template <typename Api>
void Flush_Mirror(W3DLayerTextureState &state, typename Api::Base *texture, W3DLayerTextureMirror &mirror)
{
	mirror.queued = false;
	const Render::TextureKind kind = mirror.plan.desc.kind;
	for (const Render::TextureRegion &region : mirror.dirty.Drain_Regions())
	{
		const void *bits = nullptr;
		std::uint32_t rowPitch = 0;
		std::uint32_t slicePitch = 0;
		if (!Lock_Level<Api>(texture, kind, region, bits, rowPitch, slicePitch))
		{
			++state.totals.failedUploads;
			continue;
		}
		state.Upload(mirror, region, bits, rowPitch, slicePitch);
		Unlock_Level<Api>(texture, kind, region);
	}
}

template <typename Api>
void Audit_Mirror(W3DLayerTextureState &state, typename Api::Base *texture, const W3DLayerTextureMirror &mirror,
	W3DLayerTextureAudit &audit)
{
	const Render::TextureDesc &desc = mirror.plan.desc;
	const std::uint32_t slices = desc.kind == Render::TextureKind::Cube ? 6 : 1;
	std::vector<Render::TextureRegion> regions;
	std::vector<std::vector<std::uint8_t>> expected;
	std::vector<Render::SubresourceLayout> layouts;
	for (std::uint32_t slice = 0; slice < slices; ++slice)
		for (std::uint32_t level = 0; level < desc.levels; ++level)
		{
			Render::TextureRegion region;
			region.level = level;
			region.slice = slice;
			region.width = std::max(1u, desc.width >> level);
			region.height = std::max(1u, desc.height >> level);
			region.depth = desc.kind == Render::TextureKind::Volume ? std::max(1u, desc.depth >> level) : 1;
			const void *bits = nullptr;
			std::uint32_t rowPitch = 0;
			std::uint32_t slicePitch = 0;
			if (!Lock_Level<Api>(texture, desc.kind, region, bits, rowPitch, slicePitch))
			{
				++audit.lockFailed;
				return;
			}
			std::vector<std::uint8_t> staging;
			Render::SubresourceLayout layout;
			const bool converted = state.Convert(mirror, region, bits, rowPitch, slicePitch, staging, layout);
			Unlock_Level<Api>(texture, desc.kind, region);
			if (!converted)
			{
				++audit.readbackFailed;
				return;
			}
			regions.push_back(region);
			expected.push_back(std::move(staging));
			layouts.push_back(layout);
		}
	state.Compare(mirror, regions, expected, layouts, audit);
}
}

