#pragma once

#include <cstdint>
#include <memory>
#include <vector>

namespace RetailFX
{

struct LayerCursorImage
{
	LayerCursorImage(std::uint32_t width, std::uint32_t height, std::vector<std::uint8_t> bgra);

	const std::uint32_t width;
	const std::uint32_t height;
	const std::vector<std::uint8_t> bgra;
};

struct LayerCursorState
{
	std::int32_t x = 0;
	std::int32_t y = 0;
	std::int32_t hotspotX = 0;
	std::int32_t hotspotY = 0;
	bool visible = false;
	std::shared_ptr<const LayerCursorImage> image;
};

}
