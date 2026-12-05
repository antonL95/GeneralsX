#pragma once

#include "WW3D2/RenderTextureDirtyRect.h"

namespace RetailFX
{

enum class RadarLayer : std::uint8_t
{
	Terrain,
	Objects,
	Shroud,
	Count,
};

struct RadarLayerPixels
{
	Render::LegacyFormat format = Render::LegacyFormat::Unknown;
	std::uint32_t width = 0;
	std::uint32_t height = 0;
	std::uint32_t pitch = 0;
	std::vector<std::uint8_t> pixels;
	Render::DirtyRectAccumulator dirty;
};

}
