#pragma once

#include "WW3D2/RenderDevice.h"
#include "WW3D2/RenderTextureDesc.h"
#include "WW3D2/RenderTextureDirtyRect.h"

#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

struct IDirect3DBaseTexture9;

constexpr std::uint32_t W3DLayerAllLevels = 0xffffffffu;

struct W3DLayerTextureMirror
{
	Render::TextureId id;
	Render::TexturePlan plan;
	bool effectTexture = false;
	unsigned pool = 0;
	std::string name;
	unsigned createdFrame = 0;
	bool queued = false;
	Render::DirtyRectAccumulator dirty;
};

struct W3DLayerTextureTotals
{
	std::uint64_t created = 0;
	std::uint64_t released = 0;
	std::uint64_t refused = 0;
	std::uint64_t live = 0;
	std::uint64_t writes = 0;
	std::uint64_t uploads = 0;
	std::uint64_t uploadedBytes = 0;
	std::uint64_t failedUploads = 0;
};

struct W3DLayerTextureState
{
	Render::Device *device = nullptr;
	std::unordered_map<const void *, W3DLayerTextureMirror> mirrors;
	std::set<std::string> refusals;
	W3DLayerTextureTotals totals;
	std::vector<const void *> queue;
	unsigned frame = 0;

	bool Add(const void *texture, const Render::TextureRequest &request, W3DLayerTextureMirror &mirror);
	void Forget(const void *texture);
	void Refuse(const Render::TextureRequest &request, const std::string &error);
	void Mark(const void *texture, const Render::TextureRegion *region, std::uint32_t level, std::uint32_t slice);
	void Upload(W3DLayerTextureMirror &mirror, const Render::TextureRegion &region, const void *source, std::uint32_t rowPitch,
		std::uint32_t slicePitch);
};

void Track_Effect_Texture(const std::shared_ptr<W3DLayerTextureState> &state, IDirect3DBaseTexture9 *texture);
void Flush_Effect_Mirror(W3DLayerTextureState &state, const void *texture, W3DLayerTextureMirror &mirror);
