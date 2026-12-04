#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ShaderTrial
{

struct MslBinding
{
	uint32_t binding;
	uint32_t index;
	bool push;
};

struct MslShader
{
	std::string source;
	std::string entry;
};

std::optional<MslShader> spirvToMsl(const std::vector<uint32_t> &code, bool pixel, const std::vector<MslBinding> &bindings,
	std::string &error);

}
