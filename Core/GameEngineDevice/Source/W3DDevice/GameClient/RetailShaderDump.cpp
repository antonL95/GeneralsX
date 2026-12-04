#include "W3DDevice/GameClient/RetailShaderDump.h"

#include "Common/file.h"
#include "Common/FileSystem.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

namespace RetailFX
{
namespace
{

std::string flatName(const AsciiString &path)
{
	std::string name = path.str();
	for (char &c : name)
		if (c == '/' || c == '\\' || c == ':')
			c = '_';
	return name;
}

bool copyFile(const AsciiString &path, const std::string &folder)
{
	File *file = TheFileSystem->openFile(path.str(), File::READ | File::BINARY);
	if (!file)
		return false;
	const Int size = file->size();
	std::vector<char> bytes(size > 0 ? static_cast<size_t>(size) : 0);
	const bool read = size > 0 && size <= 16 * 1024 * 1024 && file->read(bytes.data(), size) == size;
	file->close();
	if (!read)
		return false;
	std::ofstream out(folder + "/" + flatName(path), std::ios::binary);
	out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
	return static_cast<bool>(out);
}

}

bool dumpShadersIfRequested()
{
	const char *folder = std::getenv("GENERALSX_DUMP_RETAIL_SHADERS");
	if (!folder || !*folder || !TheFileSystem)
		return false;
	unsigned written = 0, failed = 0;
	for (const char *pattern : {"*.fxo", "*.vso", "*.pso"})
	{
		FilenameList names;
		TheFileSystem->getFileListInDirectory("", pattern, names, TRUE);
		for (const auto &name : names)
		{
			if (copyFile(name, folder))
				++written;
			else
				++failed;
		}
	}
	std::fprintf(stderr, "RETAIL_SHADER_DUMP written=%u failed=%u folder=%s\n", written, failed, folder);
	return true;
}

}
