#pragma once

#include <string_view>

namespace MapObjectLoadRules
{
inline bool usesOriginalOwnerInFirstPass(bool isBridge, bool walkOnTopOfWall, bool hasOriginalOwner, std::string_view originalOwner)
{
	return !isBridge && walkOnTopOfWall && hasOriginalOwner && !originalOwner.empty();
}
}
