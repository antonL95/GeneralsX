#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct IDirect3DSurface8;

namespace PictureDump
{
bool Wanted(std::uint32_t frame);
std::string Path(std::uint32_t frame);
bool Write_BGRA(const std::string &path, int width, int height, const std::uint8_t *pixels, int pitch);
bool Write_PNG_BGRA(const char *path, int width, int height, const std::uint8_t *pixels, int pitch);
bool Write_Back_Buffer(const std::string &path);
bool Read_Back_Buffer(std::vector<std::uint8_t> &pixels, int &width, int &height);
bool Read_Surface(IDirect3DSurface8 *surface, std::vector<std::uint8_t> &pixels, int &width, int &height);
}
