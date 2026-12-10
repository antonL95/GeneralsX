#pragma once

#include <cstdint>
#include <string>

namespace RetailShader::Glsl
{

std::string uniformBlock(bool pixel, uint32_t floatRegisters, uint32_t intRegisters, bool clipPlanes = false);
std::string instanceBlock(bool pixel, uint32_t registers);
std::string clipDistanceOutput();
std::string clipDistances(const std::string &position);
std::string alphaTestFunction();
std::string fogFactorFunction();
std::string samplerType(uint8_t kind);

}
