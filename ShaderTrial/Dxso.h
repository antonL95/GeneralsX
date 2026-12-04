#pragma once

#include "Capture.h"
#include "GpuRun.h"

#include <optional>
#include <string>

namespace ShaderTrial
{

std::optional<GpuProgram> dxsoProgram(const Capture &capture, bool metal, const std::string &folder, std::string &error);

}
