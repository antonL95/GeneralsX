#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

namespace RetailMenuBackground
{
	constexpr int VideoBlack = 16;

	struct Rect
	{
		float left = 0.0f;
		float top = 0.0f;
		float right = 0.0f;
		float bottom = 0.0f;
	};

	inline bool wanted(bool mainMenu, std::string_view command)
	{
		return mainMenu && command == "fadein";
	}

	inline std::optional<std::pair<int, int>> pictureRows(const std::uint8_t *pixels, int width, int height, int pitch)
	{
		const auto lit = [&](int y) {
			const std::uint8_t *row = pixels + static_cast<std::size_t>(y) * pitch;
			for (int x = 0; x < width; ++x, row += 4)
				if (std::max({row[0], row[1], row[2]}) > VideoBlack)
					return true;
			return false;
		};
		int first = 0;
		while (first < height && !lit(first))
			++first;
		if (first == height)
			return std::nullopt;
		int end = height;
		while (!lit(end - 1))
			--end;
		return std::pair{first, end};
	}

	using Rows = std::optional<std::pair<int, int>>;

	inline Rows joined(const Rows &a, const Rows &b)
	{
		if (!a || !b)
			return a ? a : b;
		return std::pair{std::min(a->first, b->first), std::max(a->second, b->second)};
	}

	inline Rect cover(float screenWidth, float screenHeight, int frameWidth, int frameHeight, int pictureTop, int pictureEnd)
	{
		const float pictureHeight = static_cast<float>(pictureEnd - pictureTop);
		const float scale = std::max(screenWidth / frameWidth, screenHeight / pictureHeight);
		const float left = (screenWidth - frameWidth * scale) * 0.5f;
		const float top = screenHeight * 0.5f - (pictureTop + pictureHeight * 0.5f) * scale;
		return {left, top, left + frameWidth * scale, top + frameHeight * scale};
	}
}
