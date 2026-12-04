#pragma once

#include "Sm.h"

#include <optional>
#include <string>

namespace ShaderTrial
{

enum class Dialect { Msl, Glsl };

constexpr unsigned varyingTexcoord = 0;
constexpr unsigned varyingColor = 8;
constexpr unsigned varyingCount = 10;
constexpr unsigned constantRegisters = 256;

struct ConstantBlock
{
	float c[constantRegisters][4];
	int32_t b[4][4];
	float viewport[4];
	float alpha[4];
};

unsigned attributeLocation(uint32_t usage, uint32_t index);
std::optional<std::string> translate(const Shader &shader, Dialect dialect, std::string &error);

}
