#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ShaderTrial
{

std::optional<std::vector<uint32_t>> compileGlsl(const std::string &source, bool pixel, std::string &error);

}
