#pragma once

#include "RetailShader/Bytecode.h"
#include "RetailShader/FixedFunction.h"
#include "RetailShader/Translator.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace RetailShader
{

std::optional<std::vector<uint32_t>> writeSpirv(const Shader &shader, const Options &options, std::string &error);
std::optional<std::vector<uint32_t>> writeFixedVertexSpirv(const FixedVertexKey &key, std::string &error);
std::optional<std::vector<uint32_t>> writeFixedPixelSpirv(const FixedPixelKey &key, std::string &error);

}
