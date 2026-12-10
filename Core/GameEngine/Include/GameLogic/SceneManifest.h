#pragma once

#include <iosfwd>
#include <string>
#include <vector>

struct SceneEntry
{
	std::string id;
	std::string mapPath;
	std::string commandsPath;
	std::string setup;
	std::string rowsPath;
	std::string loadSave;
	int seed = 0;
	unsigned int endFrame = 0;
	unsigned int maxBuildFrames = 0;
};

namespace SceneManifest
{
std::vector<SceneEntry> parse(std::istream& input, std::string& error);
}
