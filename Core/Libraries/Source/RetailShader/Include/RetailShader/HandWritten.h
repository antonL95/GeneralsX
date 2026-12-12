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
constexpr uint64_t terrainShadowDepthHash = 0xfeb9f0ed804c5fd4ull;
constexpr uint64_t terrainShadowCutoutDepthHash = 0x09c53d8b8f7e1737ull;
constexpr uint64_t terrainShadowReceiveHash = 0x26316cac92958477ull;

Translation postQuadVertex(const Options &options = {});
std::optional<Translation> shadowCasterVertex(bool skinned, bool cutout, std::string &error, const Options &options = {});
std::optional<Translation> handWrittenShader(std::span<const uint32_t> tokens, std::string &error, const Options &options = {});
std::optional<Translation> handWrittenShader(uint64_t sourceHash, std::string &error, const Options &options = {});
std::vector<NamedTranslation> handWrittenShaders();
uint64_t glslTextHash(std::string_view text);
std::optional<std::vector<uint32_t>> handWrittenSpirv(std::string_view glsl);

}
