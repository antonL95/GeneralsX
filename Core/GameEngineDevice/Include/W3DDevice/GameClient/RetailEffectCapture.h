#pragma once

#include "WW3D2/retailfxprogram.h"

#include <cstdint>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace RetailFX
{

constexpr uint32_t captureMagic = 0x43584652u;
constexpr uint32_t captureVersion = 3u;

struct CaptureSampler
{
	unsigned slot;
	std::vector<std::pair<uint32_t, uint32_t>> states;
	void *texture;
};

struct CaptureDraw
{
	std::string_view label;
	std::span<const uint8_t> vertices;
	uint32_t stride;
	std::span<const uint32_t> indices;
	bool alphaTest;
	uint8_t alphaRef;
	bool alphaBlend;
	uint32_t srcBlend;
	uint32_t dstBlend;
	bool twoSided;
	std::string_view pass{};
};

bool captureWanted(const CaptureDraw &draw);
void writeCapture(void *device, void *declaration, const CaptureDraw &draw, const Program &vs, const Program &ps,
	const Registers &vertexRegs, const Registers &pixelRegs, std::span<const CaptureSampler> samplers);
void dumpShadowSurfaceR32F(void *device, void *texture, const char *path);

}
