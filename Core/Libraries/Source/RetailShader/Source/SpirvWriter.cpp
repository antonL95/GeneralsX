#include "RetailShader/SpirvWriter.h"

#include "Analysis.h"
#include "RetailShader/SpirvBuilder.h"

#include <stdexcept>

namespace RetailShader
{

std::optional<std::vector<uint32_t>> writeSpirv(const Shader &shader, const Options &, std::string &error)
{
	error = std::string("own SPIR-V writer does not cover ") + (shader.pixel ? "ps_" : "vs_") + std::to_string(shader.major) +
		"_" + std::to_string(shader.minor) + " yet";
	return std::nullopt;
}

}
