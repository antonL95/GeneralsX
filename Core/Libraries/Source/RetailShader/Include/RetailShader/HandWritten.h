#pragma once

#include "RetailShader/Translator.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace RetailShader
{

struct NamedTranslation
{
	std::string name;
	Translation translation;
};

constexpr uint32_t postQuadTaps = 4;
constexpr uint32_t postQuadShiftRegister = postQuadTaps;

Translation postQuadVertex(const Options &options = {});
std::optional<Translation> handWrittenShader(std::span<const uint32_t> tokens, std::string &error, const Options &options = {});
std::vector<NamedTranslation> handWrittenShaders();
uint64_t glslTextHash(std::string_view text);
std::optional<std::vector<uint32_t>> handWrittenSpirv(std::string_view glsl);

}
