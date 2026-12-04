#pragma once

#include <d3d8.h>

#include <cstdint>

namespace FixedFunctionCapture
{

constexpr uint32_t captureMagic = 0x50434646u;
constexpr uint32_t captureVersion = 1u;
constexpr uint32_t capturedRenderStates = 256;
constexpr uint32_t capturedStages = 8;
constexpr uint32_t capturedStageStates = 33;
constexpr uint32_t capturedLights = 8;
constexpr uint32_t capturedPixelConstants = 8;

bool Enabled();
void Set_Frame(unsigned frame);
void Capture_Indexed_Draw(IDirect3DDevice8 *device, D3DPRIMITIVETYPE type, unsigned minIndex, unsigned vertexCount,
	unsigned startIndex, unsigned primitiveCount);
void Capture_Up_Draw(IDirect3DDevice8 *device, D3DPRIMITIVETYPE type, unsigned primitiveCount, const void *vertices,
	unsigned stride, unsigned vertexCount, const void *indices = nullptr, D3DFORMAT indexFormat = D3DFMT_INDEX16);

}
