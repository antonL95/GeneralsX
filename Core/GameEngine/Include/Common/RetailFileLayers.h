#pragma once

#include <algorithm>
#include <array>
#include <optional>
#include <string_view>

class AsciiString;

namespace RetailFileLayers
{
	bool enabled();
	void enable();
	void setBaseDirectory(const char* path);
	const AsciiString& baseDirectory();
	const AsciiString& languageDirectory();
	bool hasLooseOverride(const char* filename);
	bool modMounted();
	void mountMod();

	enum class Layer
	{
		ModLoose,
		LanguageLoose,
		Loose,
		ModArchives,
		GameArchives
	};

	inline constexpr std::array<Layer, 5> searchOrder = {
		Layer::ModLoose, Layer::LanguageLoose, Layer::Loose, Layer::ModArchives, Layer::GameArchives
	};

	inline bool isVisible(Layer layer, bool modIsMounted)
	{
		return modIsMounted || (layer != Layer::ModLoose && layer != Layer::ModArchives);
	}

	template <typename Contains>
	std::optional<Layer> resolve(Contains contains, bool modIsMounted)
	{
		for (const Layer layer : searchOrder)
		{
			if (isVisible(layer, modIsMounted) && contains(layer))
				return layer;
		}
		return std::nullopt;
	}

	inline bool archiveNameLess(std::string_view lhs, std::string_view rhs)
	{
		const auto fold = [](unsigned char ch) {
			return ch >= 'A' && ch <= 'Z' ? ch + ('a' - 'A') : int(ch);
		};
		const auto mismatch = std::mismatch(lhs.begin(), lhs.end(), rhs.begin(), rhs.end(),
			[&](char a, char b) { return fold(a) == fold(b); });
		if (mismatch.first == lhs.end() || mismatch.second == rhs.end())
			return lhs.size() == rhs.size() ? lhs < rhs : lhs.size() < rhs.size();
		return fold(*mismatch.first) < fold(*mismatch.second);
	}
}
