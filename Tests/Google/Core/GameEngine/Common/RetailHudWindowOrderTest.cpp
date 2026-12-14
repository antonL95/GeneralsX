#include <gtest/gtest.h>

#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace
{
struct WindowEntry
{
	std::string name;
	std::string status;
	size_t order = 0;
};

std::string hudWndPath()
{
	if (const char *motion = std::getenv("GENERALSX_UIMOTION_INI"))
	{
		std::string path(motion);
		const size_t slash = path.rfind('/');
		if (slash != std::string::npos)
			return path.substr(0, slash + 1) + "RetailHud.wnd";
	}
	return "Core/GameEngine/Source/GameClient/RetailHud.wnd";
}

std::map<std::string, WindowEntry> parseHudWindows(const std::string &path)
{
	std::ifstream file(path);
	if (!file)
		return {};
	std::map<std::string, WindowEntry> entries;
	std::string line;
	std::string currentName;
	size_t order = 0;
	while (std::getline(file, line))
	{
		const size_t namePos = line.find("NAME = \"");
		if (namePos != std::string::npos)
		{
			const size_t start = namePos + 8;
			const size_t end = line.find('"', start);
			if (end != std::string::npos)
			{
				currentName = line.substr(start, end - start);
				entries[currentName] = WindowEntry{currentName, {}, order++};
			}
		}
		const size_t statusPos = line.find("STATUS = ");
		if (statusPos != std::string::npos && !currentName.empty())
			entries[currentName].status = line.substr(statusPos + 9);
	}
	return entries;
}
}

TEST(RetailHudWindowOrder, EdgeContainersDrawAndLetWorldPickingThrough)
{
	const auto entries = parseHudWindows(hudWndPath());
	ASSERT_FALSE(entries.empty());
	for (const char *name : {
			"ControlBar.wnd:SpellBook",
			"ControlBar.wnd:HeroBar",
			"ControlBar.wnd:Palantir",
			"ControlBar.wnd:SideBar"})
	{
		const auto it = entries.find(name);
		ASSERT_NE(it, entries.end()) << name;
		EXPECT_EQ(it->second.status.find("SEE_THRU"), std::string::npos) << name << " status=" << it->second.status;
		EXPECT_NE(it->second.status.find("PICK_THRU"), std::string::npos) << name << " status=" << it->second.status;
	}
}

TEST(RetailHudWindowOrder, RadialMenuSitsAboveEdgeContainers)
{
	const auto entries = parseHudWindows(hudWndPath());
	ASSERT_FALSE(entries.empty());
	const auto radial = entries.find("ControlBar.wnd:RadialMenu");
	ASSERT_NE(radial, entries.end());
	for (const char *edge : {
			"ControlBar.wnd:SpellBook",
			"ControlBar.wnd:HeroBar",
			"ControlBar.wnd:Palantir",
			"ControlBar.wnd:SideBar",
			"ControlBar.wnd:GameClock"})
	{
		const auto it = entries.find(edge);
		ASSERT_NE(it, entries.end()) << edge;
		EXPECT_GT(radial->second.order, it->second.order) << "RadialMenu must appear after " << edge;
	}
}
