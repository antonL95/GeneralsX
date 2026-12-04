#pragma once

#include <cstdint>
#include <string>

namespace RetailShader::Glsl
{

std::string uniformBlock(bool pixel, uint32_t floatRegisters, uint32_t intRegisters);
std::string alphaTestFunction();
std::string fogFactorFunction();
std::string samplerType(uint8_t kind);

}
