#pragma once

#include "RetailShader/FixedDraw.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ShaderTrial
{

struct FixedDxvkBuffer
{
	bool vertex;
	bool pixel;
	uint32_t binding;
	std::vector<uint8_t> bytes;
};

struct FixedDxvkInput
{
	uint32_t location;
	uint32_t usage;
	uint32_t index;
};

struct FixedDxvkProgram
{
	std::vector<uint32_t> vertexSpirv;
	std::vector<uint32_t> pixelSpirv;
	uint32_t vertexOutputMask = 0;
	uint32_t pixelInputMask = 0;
	std::vector<FixedDxvkInput> inputs;
	std::vector<FixedDxvkBuffer> buffers;
	std::vector<uint8_t> push;
};

std::optional<FixedDxvkProgram> fixedDxvkProgram(const RetailShader::FixedDrawState &state, std::string &error);
uint32_t fixedDxvkImageSlot(uint32_t stage);

}
