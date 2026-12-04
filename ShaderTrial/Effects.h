#pragma once

#include "Big.h"
#include "retailfx.h"
#include "retailfxprogram.h"

#include <optional>
#include <string>
#include <string_view>

namespace ShaderTrial
{

std::optional<RetailFX::Effect> loadEffect(const BigArchive &archive, std::string_view member, std::string &error);
const std::vector<uint8_t> *arrayElement(const RetailFX::Effect &effect, std::string_view array, unsigned index);
std::vector<uint32_t> tokensOf(const std::vector<uint8_t> &bytes);

}
