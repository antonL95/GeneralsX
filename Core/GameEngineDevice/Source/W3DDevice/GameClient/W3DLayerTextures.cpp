#include "W3DDevice/GameClient/W3DLayerTextures.h"

#include <cstdio>

#include "W3DLayerTextureTrack.inl"

namespace
{
struct Api8
{
	using Base = IDirect3DBaseTexture8;
	using Flat = IDirect3DTexture8;
	using Cube = IDirect3DCubeTexture8;
	using Box = IDirect3DVolumeTexture8;
	using SurfaceDesc = D3DSURFACE_DESC;
	using VolumeDesc = D3DVOLUME_DESC;
};
}

bool W3DLayerTextureState::Add(const void *texture, const Render::TextureRequest &request, W3DLayerTextureMirror &mirror)
{
	std::string error;
	if (!Render::Build_Texture_Plan(request, device->Caps(), mirror.plan, &error))
	{
		Refuse(request, error);
		return false;
	}
	mirror.id = device->Create_Texture(mirror.plan.desc);
	if (!mirror.id)
	{
		Refuse(request, "device refused");
		return false;
	}
	mirrors.emplace(texture, std::move(mirror));
	++totals.created;
	++totals.live;
	return true;
}

void W3DLayerTextureState::Forget(const void *texture)
{
	const auto found = mirrors.find(texture);
	if (found == mirrors.end())
		return;
	if (device != nullptr)
		device->Release_Texture(found->second.id);
	mirrors.erase(found);
	++totals.released;
	--totals.live;
}

void W3DLayerTextureState::Refuse(const Render::TextureRequest &request, const std::string &error)
{
	++totals.refused;
	char key[200];
	std::snprintf(key, sizeof(key), "kind=%d format=%d role=%d size=%ux%ux%u %s", static_cast<int>(request.kind),
		static_cast<int>(request.legacyFormat), static_cast<int>(request.role), request.width, request.height,
		request.depth, error.c_str());
	if (refusals.insert(key).second)
		std::fprintf(stderr, "TEST layer-texture refused %s\n", key);
}

W3DLayerTextures::W3DLayerTextures(Render::Device &device)
	: Shared(std::make_shared<W3DLayerTextureState>())
{
	Shared->device = &device;
	DX8Wrapper::Set_Texture_Observer(this);
}

W3DLayerTextures::~W3DLayerTextures()
{
	DX8Wrapper::Set_Texture_Observer(nullptr);
	for (const auto &entry : Shared->mirrors)
		Shared->device->Release_Texture(entry.second.id);
	Shared->device = nullptr;
}

void W3DLayerTextures::Texture_Created(IDirect3DBaseTexture8 *texture)
{
	Track<Api8>(Shared, texture, false);
}

void W3DLayerTextures::Effect_Texture_Created(IDirect3DBaseTexture9 *texture)
{
	Track_Effect_Texture(Shared, texture);
}

const W3DLayerTextureMirror *W3DLayerTextures::Find(const void *texture) const
{
	const auto found = Shared->mirrors.find(texture);
	return found == Shared->mirrors.end() ? nullptr : &found->second;
}

W3DLayerTextureTotals W3DLayerTextures::Counts() const
{
	return Shared->totals;
}
