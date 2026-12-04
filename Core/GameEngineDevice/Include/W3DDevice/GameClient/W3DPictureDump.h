#pragma once

#include <cstdint>
#include <string>

namespace PictureDump
{
bool Wanted(std::uint32_t frame);
std::string Path(std::uint32_t frame);
bool Write_BGRA(const std::string &path, int width, int height, const std::uint8_t *pixels, int pitch);
bool Write_Back_Buffer(const std::string &path);
}
