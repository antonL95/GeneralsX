#pragma once

#include <cstdint>

constexpr std::uint32_t StableTextHash(const char* text)
{
	std::uint32_t hash = 2166136261u;
	for (; *text != '\0'; ++text)
		hash = (hash ^ static_cast<std::uint8_t>(*text)) * 16777619u;
	return hash;
}
