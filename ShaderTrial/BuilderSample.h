#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ShaderTrial
{

constexpr uint32_t builderSampleRegisters = 4;

struct BuilderSample
{
	std::vector<uint32_t> vertex;
	std::vector<uint32_t> pixel;
	std::string pixelGlsl;
};

BuilderSample builderSample();

}
