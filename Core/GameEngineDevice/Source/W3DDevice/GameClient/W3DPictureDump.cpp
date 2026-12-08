#include "W3DDevice/GameClient/W3DPictureDump.h"

#include "WW3D2/dx8wrapper.h"
#include "WW3D2/surfaceclass.h"

#include <stb_image_write.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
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
		std::error_code error;
		std::filesystem::create_directories(result.directory, error);
		if (error || !std::filesystem::is_directory(result.directory))
		{
			std::fprintf(stderr, "PICTURE folder %s cannot be created (%s), no pictures written\n", directory,
				error ? error.message().c_str() : "not a folder");
			return result;
		}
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
	{
		std::fprintf(stderr, "PICTURE %s cannot be opened, not written\n", path.c_str());
		return false;
	}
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

bool Write_PNG_BGRA(const char *path, int width, int height, const std::uint8_t *pixels, int pitch)
{
	std::vector<std::uint8_t> rgb(static_cast<std::size_t>(width) * height * 3);
	for (int y = 0; y < height; ++y)
	{
		const std::uint8_t *source = pixels + static_cast<std::size_t>(y) * pitch;
		std::uint8_t *row = rgb.data() + static_cast<std::size_t>(y) * width * 3;
		for (int x = 0; x < width; ++x)
		{
			row[x * 3 + 0] = source[x * 4 + 2];
			row[x * 3 + 1] = source[x * 4 + 1];
			row[x * 3 + 2] = source[x * 4 + 0];
		}
	}
	const bool written = stbi_write_png(path, width, height, 3, rgb.data(), width * 3) != 0;
	std::fprintf(stderr, "PICTURE %s %dx%d %s\n", path, width, height, written ? "written" : "failed");
	return written;
}

bool Read_Surface(IDirect3DSurface8 *surface, std::vector<std::uint8_t> &pixels, int &width, int &height)
{
	if (surface == nullptr)
		return false;
	D3DSURFACE_DESC desc;
	if (FAILED(surface->GetDesc(&desc)) || (desc.Format != D3DFMT_A8R8G8B8 && desc.Format != D3DFMT_X8R8G8B8))
		return false;
	SurfaceClass *copy = NEW_REF(SurfaceClass, (desc.Width, desc.Height,
		desc.Format == D3DFMT_A8R8G8B8 ? WW3D_FORMAT_A8R8G8B8 : WW3D_FORMAT_X8R8G8B8));
	DX8Wrapper::_Copy_DX8_Rects(surface, nullptr, 0, copy->Peek_D3D_Surface(), nullptr);
	int pitch = 0;
	const auto *bits = static_cast<const std::uint8_t *>(copy->Lock(&pitch));
	if (bits == nullptr)
	{
		copy->Release_Ref();
		return false;
	}
	width = static_cast<int>(desc.Width);
	height = static_cast<int>(desc.Height);
	const std::size_t rowBytes = static_cast<std::size_t>(width) * 4;
	pixels.resize(rowBytes * height);
	for (int y = 0; y < height; ++y)
	{
		std::uint8_t *row = pixels.data() + rowBytes * y;
		std::memcpy(row, bits + static_cast<std::size_t>(y) * pitch, rowBytes);
		for (int x = 0; x < width; ++x)
			row[x * 4 + 3] = 0xff;
	}
	copy->Unlock();
	copy->Release_Ref();
	return true;
}

bool Read_Back_Buffer(std::vector<std::uint8_t> &pixels, int &width, int &height)
{
	SurfaceClass *surface = DX8Wrapper::_Get_DX8_Back_Buffer();
	if (surface == nullptr)
		return false;
	const bool read = Read_Surface(surface->Peek_D3D_Surface(), pixels, width, height);
	surface->Release_Ref();
	return read;
}

bool Write_Back_Buffer(const std::string &path)
{
	std::vector<std::uint8_t> pixels;
	int width = 0;
	int height = 0;
	if (!Read_Back_Buffer(pixels, width, height))
	{
		std::fprintf(stderr, "PICTURE %s back buffer not read\n", path.c_str());
		return false;
	}
	return Write_BGRA(path, width, height, pixels.data(), width * 4);
}
}
