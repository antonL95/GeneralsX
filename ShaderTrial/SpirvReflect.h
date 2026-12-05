#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ShaderTrial
{

std::optional<std::string> describeInterface(const std::vector<uint32_t> &code, std::string &error);

}
