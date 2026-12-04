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
