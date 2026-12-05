#include "GpuRun.h"

namespace ShaderTrial
{

std::optional<Frame> renderMetal(const Capture &, const GpuProgram &, const ConstantBlock &, const ConstantBlock &,
	uint32_t, uint32_t, std::string &error)
{
	error = "Metal exists only on Apple systems";
	return std::nullopt;
}

}
