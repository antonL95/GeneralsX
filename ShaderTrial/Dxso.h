#pragma once

#include "Capture.h"
#include "GpuRun.h"
#include "Sm.h"

#include <optional>
#include <string>

namespace ShaderTrial
{

std::optional<GpuProgram> dxsoProgram(const Capture &capture, const Shader &vs, const Shader &ps,
	const ConstantBlock &vsConstants, bool metal, const std::string &folder, std::string &error);

}
