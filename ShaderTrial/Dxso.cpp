#include "Dxso.h"

namespace ShaderTrial
{

std::optional<GpuProgram> dxsoProgram(const Capture &, bool, const std::string &, std::string &error)
{
	error = "not built yet";
	return std::nullopt;
}

}
