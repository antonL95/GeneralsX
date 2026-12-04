#pragma once

#include "Sm.h"

#include <cstdint>

namespace ShaderTrial
{

constexpr unsigned constantRegisters = 256;

struct ConstantBlock
{
	float c[constantRegisters][4];
	int32_t b[4][4];
	float viewport[4];
	float alpha[4];
};

unsigned attributeLocation(uint32_t usage, uint32_t index);

}
