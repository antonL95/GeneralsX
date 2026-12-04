#include "texturecpucopy.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <map>

namespace
{
struct Store
{
	bool enabled = false;
	std::map<std::string, TextureCpuCopy> copies;
	TextureCpuCopyCounts counts;
};

Store &The_Store()
{
	static Store store;
	return store;
}

std::string Key(const char *name)
{
	std::string key = name != nullptr ? name : "";
	std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return key;
}
}

void TextureCpuCopies::Enable(bool enabled)
{
	The_Store().enabled = enabled;
	if (!enabled)
		Clear();
}

bool TextureCpuCopies::Enabled()
{
	return The_Store().enabled;
}

bool TextureCpuCopies::Wanted(const char *name, unsigned bytesPerPixel)
{
	if (!The_Store().enabled || name == nullptr || std::strlen(name) < 3)
		return false;
	if (bytesPerPixel != 2 && bytesPerPixel != 4)
		return false;
	return std::tolower(static_cast<unsigned char>(name[0])) == 'z' && std::tolower(static_cast<unsigned char>(name[1])) == 'h' &&
		std::tolower(static_cast<unsigned char>(name[2])) == 'c';
}

void TextureCpuCopies::Keep(const char *name, unsigned width, unsigned height, int format, unsigned bytesPerPixel,
	const void *bits, unsigned pitch)
{
	if (!Wanted(name, bytesPerPixel) || bits == nullptr || width == 0 || height == 0)
		return;
	const unsigned rowBytes = width * bytesPerPixel;
	if (pitch < rowBytes)
		return;
	TextureCpuCopy copy;
	copy.width = width;
	copy.height = height;
	copy.format = format;
	copy.pitch = rowBytes;
	copy.bytes.resize(std::size_t(rowBytes) * height);
	const auto *source = static_cast<const std::uint8_t *>(bits);
	for (unsigned row = 0; row < height; ++row)
		std::memcpy(copy.bytes.data() + std::size_t(row) * rowBytes, source + std::size_t(row) * pitch, rowBytes);
	Store &store = The_Store();
	store.copies[Key(name)] = std::move(copy);
	++store.counts.kept;
}

const TextureCpuCopy *TextureCpuCopies::Find(const char *name, unsigned width, unsigned height, int format)
{
	Store &store = The_Store();
	if (!store.enabled || name == nullptr)
		return nullptr;
	const auto found = store.copies.find(Key(name));
	if (found == store.copies.end())
		return nullptr;
	const TextureCpuCopy &copy = found->second;
	if (copy.width != width || copy.height != height || copy.format != format)
		return nullptr;
	return &copy;
}

void TextureCpuCopies::Count_Gpu_Read()
{
	++The_Store().counts.gpuReads;
}

void TextureCpuCopies::Count_Use()
{
	++The_Store().counts.used;
}

void TextureCpuCopies::Count_Check(bool matched)
{
	++The_Store().counts.checked;
	if (!matched)
		++The_Store().counts.mismatched;
}

TextureCpuCopyCounts TextureCpuCopies::Counts()
{
	return The_Store().counts;
}

void TextureCpuCopies::Clear()
{
	The_Store().copies.clear();
}
