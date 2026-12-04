#pragma once

#include "RetailShader/Translator.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace RetailShader
{

std::optional<Translation> handWrittenShader(std::span<const uint32_t> tokens, std::string &error, const Options &options = {});

}
