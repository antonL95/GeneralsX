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
	void Effect_Texture_Named(IDirect3DBaseTexture9 *texture, const char *name) override;
	void Set_Frame(unsigned frame);
	void Texture_Written(IDirect3DBaseTexture8 *texture, unsigned level, unsigned face, const RECT *rect) override;
	void Surface_Written(IDirect3DSurface8 *surface, const RECT *rect) override;
	void Effect_Texture_Written(IDirect3DBaseTexture9 *texture, unsigned level) override;
	void Texture_Updated(IDirect3DBaseTexture8 *source, IDirect3DBaseTexture8 *destination) override;
	void Flush();
	Render::TextureId Bind(const void *texture);
	Render::TextureId Find_External(const void *texture) const { return Shared->Find_External(texture); }
	bool Register_External(const void *texture, Render::TextureId id) { return Shared->Register_External(texture, id); }
	bool Unregister_External(const void *texture, Render::TextureId id) { return Shared->Unregister_External(texture, id); }
	void Bind_All();
	W3DLayerTextureAudit Audit(unsigned frame);

	const W3DLayerTextureMirror *Find(const void *texture) const;
	W3DLayerTextureTotals Counts() const;
	void Print_Bytes(unsigned frame) const;
	void Print_Largest(unsigned frame, std::size_t count) const;

private:
	void Flush_One(const void *texture, W3DLayerTextureMirror &mirror);
	std::shared_ptr<W3DLayerTextureState> Shared;
};
