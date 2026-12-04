#pragma once

#include "Capture.h"
#include "Reference.h"

#include <optional>
#include <string>
#include <vector>

namespace ShaderTrial
{

std::vector<std::string> fixedWayNames();
std::optional<Frame> runFixedWay(const std::string &way, const FixedCapture &capture, uint32_t width, uint32_t height,
	const std::string &folder, std::string &error);
std::string describeFixedCapture(const FixedCapture &capture);

}
