#include <d3d9.h>

#include "W3DLayerTextureTrack.inl"

namespace
{
struct Api9
{
	using Base = IDirect3DBaseTexture9;
	using Flat = IDirect3DTexture9;
	using Cube = IDirect3DCubeTexture9;
	using Box = IDirect3DVolumeTexture9;
	using SurfaceDesc = D3DSURFACE_DESC;
	using VolumeDesc = D3DVOLUME_DESC;
};
}

void Track_Effect_Texture(const std::shared_ptr<W3DLayerTextureState> &state, IDirect3DBaseTexture9 *texture)
{
	Track<Api9>(state, texture, true);
}

void Flush_Effect_Mirror(W3DLayerTextureState &state, const void *texture, W3DLayerTextureMirror &mirror)
{
	Flush_Mirror<Api9>(state, static_cast<IDirect3DBaseTexture9 *>(const_cast<void *>(texture)), mirror);
}

void Audit_Effect_Mirror(W3DLayerTextureState &state, const void *texture, const W3DLayerTextureMirror &mirror,
	W3DLayerTextureAudit &audit)
{
	Audit_Mirror<Api9>(state, static_cast<IDirect3DBaseTexture9 *>(const_cast<void *>(texture)), mirror, audit);
}
