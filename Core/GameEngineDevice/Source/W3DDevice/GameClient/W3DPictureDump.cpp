#include "W3DDevice/GameClient/W3DPictureDump.h"

#include "WW3D2/dx8wrapper.h"
#include "WW3D2/surfaceclass.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <vector>

namespace PictureDump
{
namespace
{
struct Settings
{
	bool enabled = false;
	std::set<std::uint32_t> frames;
	std::string directory;
};

const Settings &Current()
{
	static const Settings settings = [] {
		Settings result;
		const char *frames = std::getenv("GENERALSX_PICTURE_FRAMES");
		const char *directory = std::getenv("GENERALSX_PICTURE_DIR");
		if (frames == nullptr || directory == nullptr || *directory == '\0')
			return result;
		result.directory = directory;
		for (const char *cursor = frames; *cursor != '\0';)
		{
			char *end = nullptr;
			const unsigned long frame = std::strtoul(cursor, &end, 10);
			if (end == cursor)
				break;
			result.frames.insert(static_cast<std::uint32_t>(frame));
			cursor = *end == ',' ? end + 1 : end;
		}
		result.enabled = !result.frames.empty();
		return result;
	}();
	return settings;
}
}

bool Wanted(std::uint32_t frame)
{
	const Settings &settings = Current();
	return settings.enabled && settings.frames.count(frame) != 0;
}

std::string Path(std::uint32_t frame)
{
	char name[32];
	std::snprintf(name, sizeof(name), "/frame-%05u.ppm", static_cast<unsigned>(frame));
	return Current().directory + name;
}

bool Write_BGRA(const std::string &path, int width, int height, const std::uint8_t *pixels, int pitch)
{
	FILE *file = std::fopen(path.c_str(), "wb");
	if (file == nullptr)
		return false;
	std::fprintf(file, "P6\n%d %d\n255\n", width, height);
	std::vector<std::uint8_t> row(static_cast<std::size_t>(width) * 3);
	for (int y = 0; y < height; ++y)
	{
		const std::uint8_t *source = pixels + static_cast<std::size_t>(y) * pitch;
		for (int x = 0; x < width; ++x)
		{
			row[x * 3 + 0] = source[x * 4 + 2];
			row[x * 3 + 1] = source[x * 4 + 1];
			row[x * 3 + 2] = source[x * 4 + 0];
		}
		std::fwrite(row.data(), 1, row.size(), file);
	}
	const bool written = std::ferror(file) == 0;
	std::fclose(file);
	std::fprintf(stderr, "PICTURE %s %dx%d %s\n", path.c_str(), width, height, written ? "written" : "failed");
	return written;
}

bool Write_Back_Buffer(const std::string &path)
{
	SurfaceClass *surface = DX8Wrapper::_Get_DX8_Back_Buffer();
	if (surface == nullptr)
		return false;
	SurfaceClass::SurfaceDescription desc;
	surface->Get_Description(desc);
	if (desc.Format != WW3D_FORMAT_A8R8G8B8 && desc.Format != WW3D_FORMAT_X8R8G8B8)
	{
		std::fprintf(stderr, "PICTURE %s back buffer format %d not written\n", path.c_str(), static_cast<int>(desc.Format));
		surface->Release_Ref();
		return false;
	}
	SurfaceClass *copy = NEW_REF(SurfaceClass, (desc.Width, desc.Height, desc.Format));
	DX8Wrapper::_Copy_DX8_Rects(surface->Peek_D3D_Surface(), nullptr, 0, copy->Peek_D3D_Surface(), nullptr);
	surface->Release_Ref();
	int pitch = 0;
	const void *bits = copy->Lock(&pitch);
	bool written = false;
	if (bits != nullptr)
	{
		written = Write_BGRA(path, static_cast<int>(desc.Width), static_cast<int>(desc.Height),
			static_cast<const std::uint8_t *>(bits), pitch);
		copy->Unlock();
	}
	copy->Release_Ref();
	return written;
}
}
