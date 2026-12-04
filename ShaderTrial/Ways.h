#pragma once

#include "Capture.h"
#include "Reference.h"
#include "Sm.h"
#include "CaptureLayout.h"

#include <optional>
#include <string>
#include <vector>

namespace ShaderTrial
{

std::vector<std::string> wayNames();
std::optional<Frame> runWay(const std::string &way, const Capture &capture, const Shader &vs, const Shader &ps,
	const ConstantBlock &vsConstants, const ConstantBlock &psConstants, uint32_t width, uint32_t height,
	const std::string &folder, std::string &error);

}
