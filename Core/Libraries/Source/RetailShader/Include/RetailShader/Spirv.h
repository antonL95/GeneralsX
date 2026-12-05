#pragma once

#include "RetailShader/Msl.h"
#include "RetailShader/Translator.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace RetailShader
{

std::optional<std::vector<uint32_t>> spirvFromGlsl(const std::string &glsl, bool pixel, std::string &error);
std::optional<Translation> translateToSpirv(std::span<const uint32_t> tokens, const Options &options, std::string &error);
bool finishWithSpirv(Translation &translation, bool pixel, std::string &error);
MslOptions mslContract(const Interface &shaderInterface);
std::optional<Translation> translateToMslThroughSpirv(std::span<const uint32_t> tokens, const Options &options,
	std::string &error);

}
