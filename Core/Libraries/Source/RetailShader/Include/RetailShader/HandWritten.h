#pragma once

#include "RetailShader/Translator.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace RetailShader
{

constexpr uint32_t postQuadTaps = 4;
constexpr uint32_t postQuadShiftRegister = postQuadTaps;

Translation postQuadVertex();
std::optional<Translation> handWrittenShader(std::span<const uint32_t> tokens, std::string &error, const Options &options = {});

}
