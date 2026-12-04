#pragma once

#include "WW3D2/RenderDevice.h"
#include "WW3D2/RenderTextureDesc.h"

#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>

struct IDirect3DBaseTexture9;

struct W3DLayerTextureMirror
{
	Render::TextureId id;
	Render::TexturePlan plan;
	bool effectTexture = false;
	unsigned pool = 0;
	std::string name;
};

struct W3DLayerTextureTotals
{
	std::uint64_t created = 0;
	std::uint64_t released = 0;
	std::uint64_t refused = 0;
	std::uint64_t live = 0;
};

struct W3DLayerTextureState
{
	Render::Device *device = nullptr;
	std::unordered_map<const void *, W3DLayerTextureMirror> mirrors;
	std::set<std::string> refusals;
	W3DLayerTextureTotals totals;

	bool Add(const void *texture, const Render::TextureRequest &request, W3DLayerTextureMirror &mirror);
	void Forget(const void *texture);
	void Refuse(const Render::TextureRequest &request, const std::string &error);
};

void Track_Effect_Texture(const std::shared_ptr<W3DLayerTextureState> &state, IDirect3DBaseTexture9 *texture);
