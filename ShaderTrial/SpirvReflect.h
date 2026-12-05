#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ShaderTrial
{

struct StageVariable
{
	uint32_t location = 0;
	uint32_t components = 1;
	std::vector<std::vector<uint32_t>> decorations;
};

struct SamplerBinding
{
	uint32_t binding = 0;
	uint32_t dim = 1;
};

struct StageInterface
{
	std::vector<StageVariable> inputs;
	std::vector<StageVariable> outputs;
	std::vector<SamplerBinding> samplers;
};

std::optional<std::string> describeInterface(const std::vector<uint32_t> &code, std::string &error);
std::optional<StageInterface> stageInterface(const std::vector<uint32_t> &code, std::string &error);

}
