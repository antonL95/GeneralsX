#pragma once

#include <filesystem>
#include <string>

namespace UserDataPath
{
inline std::string forMac(const char* home, const char* xdgDataHome)
{
	if (xdgDataHome && *xdgDataHome)
		return (std::filesystem::path(xdgDataHome) / "GeneralsX" / "GeneralsZH").string();
	if (home && *home)
		return (std::filesystem::path(home) / "Library" / "Application Support" / "GeneralsX" / "GeneralsZH").string();
	return std::string();
}
}
