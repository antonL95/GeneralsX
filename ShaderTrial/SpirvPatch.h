#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ShaderTrial
{

bool zeroUnwrittenInput(std::vector<uint32_t> &code, uint32_t location, std::string &error);

}
