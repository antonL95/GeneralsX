#include "RenderTextureConvert.h"

#include <algorithm>
#include <cstring>

namespace Render
{
namespace
{
constexpr std::uint32_t CubeFaceCount = 6;
constexpr std::uint32_t BlockDimension = 4;

std::uint8_t Expand_2_To_8(std::uint32_t value)
{
	return static_cast<std::uint8_t>((value & 0x3u) * 0x55u);
}

std::uint8_t Expand_3_To_8(std::uint32_t value)
{
	const std::uint32_t v = value & 0x7u;
	return static_cast<std::uint8_t>((v << 5) | (v << 2) | (v >> 1));
}

std::uint8_t Expand_4_To_8(std::uint32_t value)
{
	const std::uint32_t v = value & 0xFu;
	return static_cast<std::uint8_t>((v << 4) | v);
}

std::uint8_t Expand_5_To_8(std::uint32_t value)
{
	const std::uint32_t v = value & 0x1Fu;
	return static_cast<std::uint8_t>((v << 3) | (v >> 2));
}

std::uint8_t Expand_6_To_8(std::uint32_t value)
{
	const std::uint32_t v = value & 0x3Fu;
	return static_cast<std::uint8_t>((v << 2) | (v >> 4));
}

std::uint16_t Read_U16_LE(const std::uint8_t *ptr)
{
	return static_cast<std::uint16_t>(static_cast<std::uint16_t>(ptr[0]) | (static_cast<std::uint16_t>(ptr[1]) << 8));
}

std::int8_t Expand_Signed_5_To_8(std::uint32_t raw)
{
	const std::int32_t signed5 = (raw & 0x10u) != 0 ? static_cast<std::int32_t>(raw | ~0x1Fu)
		: static_cast<std::int32_t>(raw & 0x1Fu);
	if (signed5 < 0)
		return static_cast<std::int8_t>(signed5 * 8);
	return static_cast<std::int8_t>((signed5 << 3) | (signed5 >> 1));
}

std::int8_t Unsigned_6_To_Snorm8(std::uint32_t value)
{
	return static_cast<std::int8_t>(((value & 0x3Fu) * 127u + 31u) / 63u);
}

std::int8_t Unsigned_8_To_Snorm8(std::uint8_t value)
{
	return static_cast<std::int8_t>((static_cast<std::uint32_t>(value) * 127u + 127u) / 255u);
}

bool Apply_Color_Key(const ColorKey &key, std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t &a)
{
	if (!key.enabled)
		return false;
	if (r == key.red && g == key.green && b == key.blue)
	{
		a = 0;
		return true;
	}
	return false;
}

bool Validate_Palette(const PaletteView &palette)
{
	if (!palette.entries || palette.entryCount == 0)
		return false;
	return palette.bytesPerEntry == 3 || palette.bytesPerEntry == 4;
}

void Read_Palette_Entry(const PaletteView &palette, std::uint8_t index, std::uint8_t &b, std::uint8_t &g,
	std::uint8_t &r, std::uint8_t &a)
{
	if (static_cast<std::uint32_t>(index) >= palette.entryCount)
	{
		b = 0;
		g = 0;
		r = 0;
		a = 0;
		return;
	}
	const std::uint8_t *entry = palette.entries + static_cast<std::size_t>(index) * palette.bytesPerEntry;
	if (palette.bytesPerEntry == 3)
	{
		if (palette.order == PaletteOrder::BGRA)
		{
			b = entry[0];
			g = entry[1];
			r = entry[2];
		}
		else
		{
			r = entry[0];
			g = entry[1];
			b = entry[2];
		}
		a = 0xFF;
		return;
	}
	switch (palette.order)
	{
	case PaletteOrder::BGRA:
		b = entry[0];
		g = entry[1];
		r = entry[2];
		a = entry[3];
		break;
	case PaletteOrder::RGBA:
		r = entry[0];
		g = entry[1];
		b = entry[2];
		a = entry[3];
		break;
	case PaletteOrder::ARGB:
		a = entry[0];
		r = entry[1];
		g = entry[2];
		b = entry[3];
		break;
	}
}

void Convert_Row(LegacyFormat format, std::uint32_t width, const std::uint8_t *src, std::uint8_t *dst,
	const ConvertOptions &options)
{
	switch (format)
	{
	case LegacyFormat::A8R8G8B8:
		if (!options.colorKey.enabled)
		{
			std::memcpy(dst, src, static_cast<std::size_t>(width) * 4);
			return;
		}
		for (std::uint32_t x = 0; x < width; ++x)
		{
			const std::uint8_t b = src[x * 4 + 0];
			const std::uint8_t g = src[x * 4 + 1];
			const std::uint8_t r = src[x * 4 + 2];
			std::uint8_t a = src[x * 4 + 3];
			Apply_Color_Key(options.colorKey, r, g, b, a);
			dst[x * 4 + 0] = b;
			dst[x * 4 + 1] = g;
			dst[x * 4 + 2] = r;
			dst[x * 4 + 3] = a;
		}
		return;

	case LegacyFormat::X8R8G8B8:
		for (std::uint32_t x = 0; x < width; ++x)
		{
			const std::uint8_t b = src[x * 4 + 0];
			const std::uint8_t g = src[x * 4 + 1];
			const std::uint8_t r = src[x * 4 + 2];
			std::uint8_t a = 0xFF;
			Apply_Color_Key(options.colorKey, r, g, b, a);
			dst[x * 4 + 0] = b;
			dst[x * 4 + 1] = g;
			dst[x * 4 + 2] = r;
			dst[x * 4 + 3] = a;
		}
		return;

	case LegacyFormat::R8G8B8:
		for (std::uint32_t x = 0; x < width; ++x)
		{
			const std::uint8_t b = src[x * 3 + 0];
			const std::uint8_t g = src[x * 3 + 1];
			const std::uint8_t r = src[x * 3 + 2];
			std::uint8_t a = 0xFF;
			Apply_Color_Key(options.colorKey, r, g, b, a);
			dst[x * 4 + 0] = b;
			dst[x * 4 + 1] = g;
			dst[x * 4 + 2] = r;
			dst[x * 4 + 3] = a;
		}
		return;

	case LegacyFormat::R5G6B5:
		for (std::uint32_t x = 0; x < width; ++x)
		{
			const std::uint16_t v = Read_U16_LE(src + static_cast<std::size_t>(x) * 2);
			const std::uint8_t b = Expand_5_To_8(v);
			const std::uint8_t g = Expand_6_To_8(v >> 5);
			const std::uint8_t r = Expand_5_To_8(v >> 11);
			std::uint8_t a = 0xFF;
			Apply_Color_Key(options.colorKey, r, g, b, a);
			dst[x * 4 + 0] = b;
			dst[x * 4 + 1] = g;
			dst[x * 4 + 2] = r;
			dst[x * 4 + 3] = a;
		}
		return;

	case LegacyFormat::X1R5G5B5:
		for (std::uint32_t x = 0; x < width; ++x)
		{
			const std::uint16_t v = Read_U16_LE(src + static_cast<std::size_t>(x) * 2);
			const std::uint8_t b = Expand_5_To_8(v);
			const std::uint8_t g = Expand_5_To_8(v >> 5);
			const std::uint8_t r = Expand_5_To_8(v >> 10);
			std::uint8_t a = 0xFF;
			Apply_Color_Key(options.colorKey, r, g, b, a);
			dst[x * 4 + 0] = b;
			dst[x * 4 + 1] = g;
			dst[x * 4 + 2] = r;
			dst[x * 4 + 3] = a;
		}
		return;

	case LegacyFormat::A1R5G5B5:
		for (std::uint32_t x = 0; x < width; ++x)
		{
			const std::uint16_t v = Read_U16_LE(src + static_cast<std::size_t>(x) * 2);
			const std::uint8_t b = Expand_5_To_8(v);
			const std::uint8_t g = Expand_5_To_8(v >> 5);
			const std::uint8_t r = Expand_5_To_8(v >> 10);
			std::uint8_t a = (v & 0x8000u) != 0 ? 0xFF : 0x00;
			Apply_Color_Key(options.colorKey, r, g, b, a);
			dst[x * 4 + 0] = b;
			dst[x * 4 + 1] = g;
			dst[x * 4 + 2] = r;
			dst[x * 4 + 3] = a;
		}
		return;

	case LegacyFormat::A4R4G4B4:
		for (std::uint32_t x = 0; x < width; ++x)
		{
			const std::uint16_t v = Read_U16_LE(src + static_cast<std::size_t>(x) * 2);
			const std::uint8_t b = Expand_4_To_8(v);
			const std::uint8_t g = Expand_4_To_8(v >> 4);
			const std::uint8_t r = Expand_4_To_8(v >> 8);
			std::uint8_t a = Expand_4_To_8(v >> 12);
			Apply_Color_Key(options.colorKey, r, g, b, a);
			dst[x * 4 + 0] = b;
			dst[x * 4 + 1] = g;
			dst[x * 4 + 2] = r;
			dst[x * 4 + 3] = a;
		}
		return;

	case LegacyFormat::X4R4G4B4:
		for (std::uint32_t x = 0; x < width; ++x)
		{
			const std::uint16_t v = Read_U16_LE(src + static_cast<std::size_t>(x) * 2);
			const std::uint8_t b = Expand_4_To_8(v);
			const std::uint8_t g = Expand_4_To_8(v >> 4);
			const std::uint8_t r = Expand_4_To_8(v >> 8);
			std::uint8_t a = 0xFF;
			Apply_Color_Key(options.colorKey, r, g, b, a);
			dst[x * 4 + 0] = b;
			dst[x * 4 + 1] = g;
			dst[x * 4 + 2] = r;
			dst[x * 4 + 3] = a;
		}
		return;

	case LegacyFormat::R3G3B2:
		for (std::uint32_t x = 0; x < width; ++x)
		{
			const std::uint8_t v = src[x];
			const std::uint8_t b = Expand_2_To_8(v);
			const std::uint8_t g = Expand_3_To_8(v >> 2);
			const std::uint8_t r = Expand_3_To_8(v >> 5);
			std::uint8_t a = 0xFF;
			Apply_Color_Key(options.colorKey, r, g, b, a);
			dst[x * 4 + 0] = b;
			dst[x * 4 + 1] = g;
			dst[x * 4 + 2] = r;
			dst[x * 4 + 3] = a;
		}
		return;

	case LegacyFormat::A8R3G3B2:
		for (std::uint32_t x = 0; x < width; ++x)
		{
			const std::uint16_t v = Read_U16_LE(src + static_cast<std::size_t>(x) * 2);
			const std::uint8_t b = Expand_2_To_8(v);
			const std::uint8_t g = Expand_3_To_8(v >> 2);
			const std::uint8_t r = Expand_3_To_8(v >> 5);
			std::uint8_t a = static_cast<std::uint8_t>(v >> 8);
			Apply_Color_Key(options.colorKey, r, g, b, a);
			dst[x * 4 + 0] = b;
			dst[x * 4 + 1] = g;
			dst[x * 4 + 2] = r;
			dst[x * 4 + 3] = a;
		}
		return;

	case LegacyFormat::A8:
		std::memcpy(dst, src, width);
		return;

	case LegacyFormat::L8:
		for (std::uint32_t x = 0; x < width; ++x)
		{
			const std::uint8_t l = src[x];
			std::uint8_t a = 0xFF;
			Apply_Color_Key(options.colorKey, l, l, l, a);
			dst[x * 4 + 0] = l;
			dst[x * 4 + 1] = l;
			dst[x * 4 + 2] = l;
			dst[x * 4 + 3] = a;
		}
		return;

	case LegacyFormat::A8L8:
		for (std::uint32_t x = 0; x < width; ++x)
		{
			const std::uint8_t l = src[x * 2 + 0];
			std::uint8_t a = src[x * 2 + 1];
			Apply_Color_Key(options.colorKey, l, l, l, a);
			dst[x * 4 + 0] = l;
			dst[x * 4 + 1] = l;
			dst[x * 4 + 2] = l;
			dst[x * 4 + 3] = a;
		}
		return;

	case LegacyFormat::A4L4:
		for (std::uint32_t x = 0; x < width; ++x)
		{
			const std::uint8_t v = src[x];
			const std::uint8_t l = Expand_4_To_8(v);
			std::uint8_t a = Expand_4_To_8(v >> 4);
			Apply_Color_Key(options.colorKey, l, l, l, a);
			dst[x * 4 + 0] = l;
			dst[x * 4 + 1] = l;
			dst[x * 4 + 2] = l;
			dst[x * 4 + 3] = a;
		}
		return;

	case LegacyFormat::P8:
		for (std::uint32_t x = 0; x < width; ++x)
		{
			std::uint8_t b = 0;
			std::uint8_t g = 0;
			std::uint8_t r = 0;
			std::uint8_t a = 0xFF;
			Read_Palette_Entry(options.palette, src[x], b, g, r, a);
			Apply_Color_Key(options.colorKey, r, g, b, a);
			dst[x * 4 + 0] = b;
			dst[x * 4 + 1] = g;
			dst[x * 4 + 2] = r;
			dst[x * 4 + 3] = a;
		}
		return;

	case LegacyFormat::A8P8:
		for (std::uint32_t x = 0; x < width; ++x)
		{
			std::uint8_t b = 0;
			std::uint8_t g = 0;
			std::uint8_t r = 0;
			std::uint8_t unusedAlpha = 0xFF;
			Read_Palette_Entry(options.palette, src[x * 2 + 0], b, g, r, unusedAlpha);
			std::uint8_t a = src[x * 2 + 1];
			Apply_Color_Key(options.colorKey, r, g, b, a);
			dst[x * 4 + 0] = b;
			dst[x * 4 + 1] = g;
			dst[x * 4 + 2] = r;
			dst[x * 4 + 3] = a;
		}
		return;

	case LegacyFormat::V8U8:
		std::memcpy(dst, src, static_cast<std::size_t>(width) * 2);
		return;

	case LegacyFormat::L6V5U5:
		for (std::uint32_t x = 0; x < width; ++x)
		{
			const std::uint16_t v = Read_U16_LE(src + static_cast<std::size_t>(x) * 2);
			dst[x * 4 + 0] = static_cast<std::uint8_t>(Expand_Signed_5_To_8(v));
			dst[x * 4 + 1] = static_cast<std::uint8_t>(Expand_Signed_5_To_8(v >> 5));
			dst[x * 4 + 2] = static_cast<std::uint8_t>(Unsigned_6_To_Snorm8(v >> 10));
			dst[x * 4 + 3] = 0x7F;
		}
		return;

	case LegacyFormat::X8L8V8U8:
		for (std::uint32_t x = 0; x < width; ++x)
		{
			dst[x * 4 + 0] = src[x * 4 + 0];
			dst[x * 4 + 1] = src[x * 4 + 1];
			dst[x * 4 + 2] = static_cast<std::uint8_t>(Unsigned_8_To_Snorm8(src[x * 4 + 2]));
			dst[x * 4 + 3] = 0x7F;
		}
		return;

	case LegacyFormat::R32Float:
		std::memcpy(dst, src, static_cast<std::size_t>(width) * 4);
		return;

	default:
		return;
	}
}
}

bool Is_Premultiplied_Alpha(LegacyFormat format)
{
	return format == LegacyFormat::DXT2 || format == LegacyFormat::DXT4;
}

TargetFormatInfo Target_Format_Info(LegacyFormat format, bool supportsDepth24Stencil8, bool hasColorKey, bool supportsPacked16)
{
	return {Target_Pixel_Format(format, supportsDepth24Stencil8, hasColorKey, supportsPacked16), Is_Premultiplied_Alpha(format)};
}

bool Is_Packed16_Format(PixelFormat format)
{
	return format == PixelFormat::BGR5A1 || format == PixelFormat::BGR5X1 || format == PixelFormat::B5G6R5;
}

PixelFormat Target_Pixel_Format(LegacyFormat format, bool supportsDepth24Stencil8, bool hasColorKey, bool supportsPacked16)
{
	if (supportsPacked16 && !hasColorKey)
	{
		switch (format)
		{
		case LegacyFormat::A1R5G5B5:
			return PixelFormat::BGR5A1;
		case LegacyFormat::X1R5G5B5:
			return PixelFormat::BGR5X1;
		case LegacyFormat::R5G6B5:
			return PixelFormat::B5G6R5;
		default:
			break;
		}
	}
	switch (format)
	{
	case LegacyFormat::A8R8G8B8:
	case LegacyFormat::A1R5G5B5:
	case LegacyFormat::A4R4G4B4:
	case LegacyFormat::A8R3G3B2:
	case LegacyFormat::A8L8:
	case LegacyFormat::A4L4:
	case LegacyFormat::P8:
	case LegacyFormat::A8P8:
		return PixelFormat::BGRA8;

	case LegacyFormat::X8R8G8B8:
	case LegacyFormat::R8G8B8:
	case LegacyFormat::R5G6B5:
	case LegacyFormat::X1R5G5B5:
	case LegacyFormat::X4R4G4B4:
	case LegacyFormat::R3G3B2:
	case LegacyFormat::L8:
		return hasColorKey ? PixelFormat::BGRA8 : PixelFormat::BGRX8;

	case LegacyFormat::A8:
		return PixelFormat::A8;

	case LegacyFormat::DXT1:
		return PixelFormat::BC1;

	case LegacyFormat::DXT2:
	case LegacyFormat::DXT3:
		return PixelFormat::BC2;

	case LegacyFormat::DXT4:
	case LegacyFormat::DXT5:
		return PixelFormat::BC3;

	case LegacyFormat::V8U8:
		return PixelFormat::RG8Snorm;

	case LegacyFormat::L6V5U5:
	case LegacyFormat::X8L8V8U8:
		return PixelFormat::RGBA8Snorm;

	case LegacyFormat::R32Float:
		return PixelFormat::R32Float;

	case LegacyFormat::D16:
		return PixelFormat::Depth16;

	case LegacyFormat::D24S8:
	case LegacyFormat::D24X8:
	case LegacyFormat::D24X4S4:
	case LegacyFormat::D15S1:
		return supportsDepth24Stencil8 ? PixelFormat::Depth24Stencil8 : PixelFormat::Depth32FloatStencil8;

	case LegacyFormat::D32:
		return PixelFormat::Depth32Float;

	case LegacyFormat::Unknown:
		return PixelFormat::Undefined;
	}
	return PixelFormat::Undefined;
}

bool Is_Block_Compressed(LegacyFormat format)
{
	switch (format)
	{
	case LegacyFormat::DXT1:
	case LegacyFormat::DXT2:
	case LegacyFormat::DXT3:
	case LegacyFormat::DXT4:
	case LegacyFormat::DXT5:
		return true;
	default:
		return false;
	}
}

bool Is_Block_Compressed(PixelFormat format)
{
	return format == PixelFormat::BC1 || format == PixelFormat::BC2 || format == PixelFormat::BC3;
}

bool Is_Depth_Format(LegacyFormat format)
{
	switch (format)
	{
	case LegacyFormat::D16:
	case LegacyFormat::D24S8:
	case LegacyFormat::D24X8:
	case LegacyFormat::D24X4S4:
	case LegacyFormat::D15S1:
	case LegacyFormat::D32:
		return true;
	default:
		return false;
	}
}

bool Is_Depth_Format(PixelFormat format)
{
	switch (format)
	{
	case PixelFormat::Depth16:
	case PixelFormat::Depth32Float:
	case PixelFormat::Depth32FloatStencil8:
	case PixelFormat::Depth24Stencil8:
		return true;
	default:
		return false;
	}
}

std::uint32_t Source_Bytes_Per_Element(LegacyFormat format)
{
	switch (format)
	{
	case LegacyFormat::R3G3B2:
	case LegacyFormat::A8:
	case LegacyFormat::P8:
	case LegacyFormat::L8:
	case LegacyFormat::A4L4:
		return 1;
	case LegacyFormat::R5G6B5:
	case LegacyFormat::X1R5G5B5:
	case LegacyFormat::A1R5G5B5:
	case LegacyFormat::A4R4G4B4:
	case LegacyFormat::A8R3G3B2:
	case LegacyFormat::X4R4G4B4:
	case LegacyFormat::A8P8:
	case LegacyFormat::A8L8:
	case LegacyFormat::V8U8:
	case LegacyFormat::L6V5U5:
		return 2;
	case LegacyFormat::R8G8B8:
		return 3;
	case LegacyFormat::A8R8G8B8:
	case LegacyFormat::X8R8G8B8:
	case LegacyFormat::X8L8V8U8:
	case LegacyFormat::R32Float:
		return 4;
	case LegacyFormat::DXT1:
		return 8;
	case LegacyFormat::DXT2:
	case LegacyFormat::DXT3:
	case LegacyFormat::DXT4:
	case LegacyFormat::DXT5:
		return 16;
	default:
		return 0;
	}
}

std::uint32_t Pixel_Bytes_Per_Element(PixelFormat format)
{
	switch (format)
	{
	case PixelFormat::R8:
	case PixelFormat::A8:
		return 1;
	case PixelFormat::RG8Snorm:
	case PixelFormat::BGR5A1:
	case PixelFormat::BGR5X1:
	case PixelFormat::B5G6R5:
		return 2;
	case PixelFormat::RGBA8:
	case PixelFormat::BGRA8:
	case PixelFormat::BGRX8:
	case PixelFormat::RGBA8Snorm:
	case PixelFormat::R32Float:
		return 4;
	case PixelFormat::RGBA16Float:
	case PixelFormat::BC1:
		return 8;
	case PixelFormat::BC2:
	case PixelFormat::BC3:
	case PixelFormat::RGBA32Float:
		return 16;
	default:
		return 0;
	}
}

std::uint32_t Mip_Extent(std::uint32_t baseExtent, std::uint32_t level)
{
	if (baseExtent == 0)
		return 0;
	if (level >= 32)
		return 1;
	const std::uint32_t shifted = baseExtent >> level;
	return shifted > 0 ? shifted : 1;
}

std::uint32_t Mip_Level_Count(std::uint32_t width, std::uint32_t height, std::uint32_t depth)
{
	std::uint32_t maxExtent = std::max(width, std::max(height, depth));
	if (maxExtent == 0)
		return 0;
	std::uint32_t levels = 1;
	while (maxExtent > 1)
	{
		maxExtent >>= 1;
		++levels;
	}
	return levels;
}

bool Is_Valid_Block_Region(const TextureRegion &region, std::uint32_t levelWidth, std::uint32_t levelHeight)
{
	if (region.width == 0 || region.height == 0 || region.depth == 0)
		return false;
	if (region.x >= levelWidth || region.y >= levelHeight)
		return false;
	if (region.width > levelWidth - region.x || region.height > levelHeight - region.y)
		return false;
	if ((region.x % BlockDimension) != 0 || (region.y % BlockDimension) != 0)
		return false;
	const bool widthAligned = (region.width % BlockDimension) == 0 || (region.x + region.width) == levelWidth;
	const bool heightAligned = (region.height % BlockDimension) == 0 || (region.y + region.height) == levelHeight;
	return widthAligned && heightAligned;
}

SubresourceLayout Compute_Source_Layout(LegacyFormat format, std::uint32_t width, std::uint32_t height,
	std::uint32_t depth)
{
	SubresourceLayout layout;
	const std::uint32_t elementBytes = Source_Bytes_Per_Element(format);
	if (elementBytes == 0 || width == 0 || height == 0 || depth == 0)
		return layout;
	layout.width = width;
	layout.height = height;
	layout.depth = depth;
	if (Is_Block_Compressed(format))
	{
		const std::uint64_t blocksX = (static_cast<std::uint64_t>(width) + BlockDimension - 1) / BlockDimension;
		const std::uint64_t blocksY = (static_cast<std::uint64_t>(height) + BlockDimension - 1) / BlockDimension;
		layout.rowBytes = static_cast<std::uint32_t>(blocksX * elementBytes);
		layout.rowCount = static_cast<std::uint32_t>(blocksY);
	}
	else
	{
		layout.rowBytes = static_cast<std::uint32_t>(static_cast<std::uint64_t>(width) * elementBytes);
		layout.rowCount = height;
	}
	layout.sliceBytes = static_cast<std::uint32_t>(static_cast<std::uint64_t>(layout.rowBytes) * layout.rowCount);
	layout.totalBytes = static_cast<std::uint64_t>(layout.sliceBytes) * depth;
	return layout;
}

SubresourceLayout Compute_Destination_Layout(PixelFormat format, std::uint32_t width, std::uint32_t height,
	std::uint32_t depth)
{
	SubresourceLayout layout;
	const std::uint32_t elementBytes = Pixel_Bytes_Per_Element(format);
	if (elementBytes == 0 || width == 0 || height == 0 || depth == 0)
		return layout;
	layout.width = width;
	layout.height = height;
	layout.depth = depth;
	if (Is_Block_Compressed(format))
	{
		const std::uint64_t blocksX = (static_cast<std::uint64_t>(width) + BlockDimension - 1) / BlockDimension;
		const std::uint64_t blocksY = (static_cast<std::uint64_t>(height) + BlockDimension - 1) / BlockDimension;
		layout.rowBytes = static_cast<std::uint32_t>(blocksX * elementBytes);
		layout.rowCount = static_cast<std::uint32_t>(blocksY);
	}
	else
	{
		layout.rowBytes = static_cast<std::uint32_t>(static_cast<std::uint64_t>(width) * elementBytes);
		layout.rowCount = height;
	}
	layout.sliceBytes = static_cast<std::uint32_t>(static_cast<std::uint64_t>(layout.rowBytes) * layout.rowCount);
	layout.totalBytes = static_cast<std::uint64_t>(layout.sliceBytes) * depth;
	return layout;
}

bool Convert_Subresource(const ConvertSubresourceDesc &desc)
{
	if (!desc.source || !desc.destination || desc.width == 0 || desc.height == 0 || desc.depth == 0)
		return false;
	if (Is_Depth_Format(desc.sourceFormat))
		return false;
	const PixelFormat targetFormat = Target_Pixel_Format(desc.sourceFormat, desc.options.supportsDepth24Stencil8,
		desc.options.colorKey.enabled, desc.options.supportsPacked16);
	if (targetFormat == PixelFormat::Undefined)
		return false;
	if ((desc.sourceFormat == LegacyFormat::P8 || desc.sourceFormat == LegacyFormat::A8P8) &&
		!Validate_Palette(desc.options.palette))
		return false;

	const SubresourceLayout srcLayout = Compute_Source_Layout(desc.sourceFormat, desc.width, desc.height, desc.depth);
	const SubresourceLayout dstLayout = Compute_Destination_Layout(targetFormat, desc.width, desc.height, desc.depth);
	if (srcLayout.rowBytes == 0 || dstLayout.rowBytes == 0)
		return false;

	const std::uint32_t srcRowPitch = desc.sourceRowPitch != 0 ? desc.sourceRowPitch : srcLayout.rowBytes;
	const std::uint32_t dstRowPitch = desc.destinationRowPitch != 0 ? desc.destinationRowPitch : dstLayout.rowBytes;
	if (srcRowPitch < srcLayout.rowBytes || dstRowPitch < dstLayout.rowBytes)
		return false;

	const std::uint64_t minSrcSlice = static_cast<std::uint64_t>(srcRowPitch) * srcLayout.rowCount;
	const std::uint64_t minDstSlice = static_cast<std::uint64_t>(dstRowPitch) * dstLayout.rowCount;
	const std::uint32_t srcSlicePitch = desc.sourceSlicePitch != 0 ? desc.sourceSlicePitch
		: static_cast<std::uint32_t>(minSrcSlice);
	const std::uint32_t dstSlicePitch = desc.destinationSlicePitch != 0 ? desc.destinationSlicePitch
		: static_cast<std::uint32_t>(minDstSlice);
	if (desc.depth > 1 && (srcSlicePitch < minSrcSlice || dstSlicePitch < minDstSlice))
		return false;

	const auto *srcBase = static_cast<const std::uint8_t *>(desc.source);
	auto *dstBase = static_cast<std::uint8_t *>(desc.destination);

	if (Is_Block_Compressed(desc.sourceFormat) || Is_Packed16_Format(targetFormat))
	{
		for (std::uint32_t z = 0; z < desc.depth; ++z)
		{
			const std::uint8_t *srcSlice = srcBase + static_cast<std::size_t>(z) * srcSlicePitch;
			std::uint8_t *dstSlice = dstBase + static_cast<std::size_t>(z) * dstSlicePitch;
			for (std::uint32_t row = 0; row < srcLayout.rowCount; ++row)
			{
				std::memcpy(dstSlice + static_cast<std::size_t>(row) * dstRowPitch,
					srcSlice + static_cast<std::size_t>(row) * srcRowPitch, srcLayout.rowBytes);
			}
		}
		return true;
	}

	for (std::uint32_t z = 0; z < desc.depth; ++z)
	{
		const std::uint8_t *srcSlice = srcBase + static_cast<std::size_t>(z) * srcSlicePitch;
		std::uint8_t *dstSlice = dstBase + static_cast<std::size_t>(z) * dstSlicePitch;
		for (std::uint32_t y = 0; y < desc.height; ++y)
		{
			Convert_Row(desc.sourceFormat, desc.width, srcSlice + static_cast<std::size_t>(y) * srcRowPitch,
				dstSlice + static_cast<std::size_t>(y) * dstRowPitch, desc.options);
		}
	}
	return true;
}

bool Convert_Mip_Chain(const ConvertMipChainDesc &desc)
{
	if (!desc.levels || desc.levelCount == 0 || desc.baseWidth == 0 || desc.baseHeight == 0)
		return false;
	if (desc.kind == TextureKind::Texture2D && desc.baseDepth != 1)
		return false;
	if (desc.kind == TextureKind::Cube && desc.baseWidth != desc.baseHeight)
		return false;
	if (desc.kind == TextureKind::Volume && desc.baseDepth == 0)
		return false;

	const std::uint32_t maxLevels = Mip_Level_Count(desc.baseWidth, desc.baseHeight,
		desc.kind == TextureKind::Volume ? desc.baseDepth : 1);
	if (desc.levelCount > maxLevels)
		return false;

	for (std::uint32_t level = 0; level < desc.levelCount; ++level)
	{
		const std::uint32_t w = Mip_Extent(desc.baseWidth, level);
		const std::uint32_t h = Mip_Extent(desc.baseHeight, level);
		const std::uint32_t d = desc.kind == TextureKind::Cube ? CubeFaceCount
			: (desc.kind == TextureKind::Volume ? Mip_Extent(desc.baseDepth, level) : 1);

		ConvertSubresourceDesc sub;
		sub.sourceFormat = desc.sourceFormat;
		sub.width = w;
		sub.height = h;
		sub.depth = d;
		sub.source = desc.levels[level].source;
		sub.sourceRowPitch = desc.levels[level].sourceRowPitch;
		sub.sourceSlicePitch = desc.levels[level].sourceSlicePitch;
		sub.destination = desc.levels[level].destination;
		sub.destinationRowPitch = desc.levels[level].destinationRowPitch;
		sub.destinationSlicePitch = desc.levels[level].destinationSlicePitch;
		sub.options = desc.options;
		if (!Convert_Subresource(sub))
			return false;
	}
	return true;
}
}
