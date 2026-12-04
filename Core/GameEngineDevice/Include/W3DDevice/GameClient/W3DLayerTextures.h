#pragma once

#include "W3DDevice/GameClient/W3DLayerTextureState.h"
#include "WW3D2/dx8wrapper.h"

#include <memory>

class W3DLayerTextures final : public DX8TextureObserver
{
public:
	explicit W3DLayerTextures(Render::Device &device);
	~W3DLayerTextures();
	W3DLayerTextures(const W3DLayerTextures &) = delete;
	W3DLayerTextures &operator=(const W3DLayerTextures &) = delete;

	void Texture_Created(IDirect3DBaseTexture8 *texture) override;
	void Effect_Texture_Created(IDirect3DBaseTexture9 *texture) override;
	void Texture_Named(IDirect3DBaseTexture8 *texture, const char *name) override;

	const W3DLayerTextureMirror *Find(const void *texture) const;
	W3DLayerTextureTotals Counts() const;
	void Print_Bytes(unsigned frame) const;
	void Print_Largest(unsigned frame, std::size_t count) const;

private:
	std::shared_ptr<W3DLayerTextureState> Shared;
};
