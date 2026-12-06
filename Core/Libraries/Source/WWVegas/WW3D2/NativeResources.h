#pragma once

#include <d3d8.h>

#include <cstdint>

namespace NativeD3D8
{

IDirect3D8 *Create_Interface();
IDirect3DTexture8 *Create_Texture2D(std::uint32_t width, std::uint32_t height, std::uint32_t levels,
	DWORD usage, D3DFORMAT format, D3DPOOL pool);
IDirect3DCubeTexture8 *Create_Cube_Texture(std::uint32_t edgeLength, std::uint32_t levels,
	DWORD usage, D3DFORMAT format, D3DPOOL pool);
IDirect3DVolumeTexture8 *Create_Volume_Texture(std::uint32_t width, std::uint32_t height, std::uint32_t depth,
	std::uint32_t levels, DWORD usage, D3DFORMAT format, D3DPOOL pool);
IDirect3DSurface8 *Create_Surface(std::uint32_t width, std::uint32_t height, D3DFORMAT format);
IDirect3DVertexBuffer8 *Create_Vertex_Buffer(std::uint32_t length, DWORD usage, DWORD fvf, D3DPOOL pool);
IDirect3DIndexBuffer8 *Create_Index_Buffer(std::uint32_t length, DWORD usage, D3DFORMAT format, D3DPOOL pool);
HRESULT Copy_Texture(IDirect3DBaseTexture8 *source, IDirect3DBaseTexture8 *destination);

}
