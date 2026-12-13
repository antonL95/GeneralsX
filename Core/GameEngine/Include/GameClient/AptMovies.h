#pragma once

#include "GameClient/AptTimeline.h"

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

class AptMovies
{
public:
	const AptTimeline *timeline(std::string_view movie, Int character = 0);
	const AptTimeline *exported(std::string_view movie, std::string_view exportName);
	AptTimeline::Resolver resolver(std::string_view movie);

private:
	struct Movie
	{
		std::vector<uint8_t> apt;
		std::vector<uint8_t> constants;
		std::vector<UnsignedInt> characters;
		std::map<UnsignedInt, std::pair<std::string, std::string>> imports;
		std::map<std::string, UnsignedInt> exports;
		UnsignedInt root = 0;
		std::map<Int, std::unique_ptr<AptTimeline>> timelines;
	};

	Movie *load(const std::string &name);
	const AptTimeline *resolve(const std::string &movie, Int character);

	std::map<std::string, std::unique_ptr<Movie>> m_movies;
};
