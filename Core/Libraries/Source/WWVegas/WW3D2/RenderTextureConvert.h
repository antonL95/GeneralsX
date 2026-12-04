#pragma once

#include "RenderDevice.h"

#include <cstddef>
#include <cstdint>

namespace Render
{
enum class LegacyFormat : std::uint8_t
{
	Unknown,
	R8G8B8,
	A8R8G8B8,
	X8R8G8B8,
	R5G6B5,
	X1R5G5B5,
	A1R5G5B5,
	A4R4G4B4,
	R3G3B2,
	A8,
	A8R3G3B2,
	X4R4G4B4,
	A8P8,
	P8,
	L8,
	A8L8,
	A4L4,
	V8U8,
	L6V5U5,
	X8L8V8U8,
	DXT1,
	DXT2,
	DXT3,
	DXT4,
	DXT5,
	R32Float,
	D16,
	D24S8,
	D24X8,
	D24X4S4,
	D15S1,
	D32
};

enum class PaletteOrder : std::uint8_t
{
	BGRA,
	RGBA,
	ARGB
};

struct PaletteView
{
	const std::uint8_t *entries = nullptr;
	std::uint32_t entryCount = 0;
	std::uint8_t bytesPerEntry = 4;
	PaletteOrder order = PaletteOrder::BGRA;
};

struct ColorKey
{
	bool enabled = false;
	std::uint8_t red = 0;
	std::uint8_t green = 0;
	std::uint8_t blue = 0;
};

struct ConvertOptions
{
	PaletteView palette;
	ColorKey colorKey;
	bool supportsDepth24Stencil8 = false;
	bool supportsPacked16 = false;
	bool supportsBlockCompression = true;
};

struct SubresourceLayout
{
	std::uint32_t width = 0;
	std::uint32_t height = 0;
	std::uint32_t depth = 0;
	std::uint32_t rowBytes = 0;
	std::uint32_t rowCount = 0;
	std::uint32_t sliceBytes = 0;
	std::uint64_t totalBytes = 0;
};

struct TargetFormatInfo
{
	PixelFormat format = PixelFormat::Undefined;
	bool premultipliedAlpha = false;
};

struct ConvertSubresourceDesc
{
	LegacyFormat sourceFormat = LegacyFormat::Unknown;
	std::uint32_t width = 0;
	std::uint32_t height = 0;
	std::uint32_t depth = 1;
	const void *source = nullptr;
	std::uint32_t sourceRowPitch = 0;
	std::uint32_t sourceSlicePitch = 0;
	void *destination = nullptr;
	std::uint32_t destinationRowPitch = 0;
	std::uint32_t destinationSlicePitch = 0;
	ConvertOptions options;
};

struct MipLevelData
{
	const void *source = nullptr;
	std::uint32_t sourceRowPitch = 0;
	std::uint32_t sourceSlicePitch = 0;
	void *destination = nullptr;
	std::uint32_t destinationRowPitch = 0;
	std::uint32_t destinationSlicePitch = 0;
};

struct ConvertMipChainDesc
{
	TextureKind kind = TextureKind::Texture2D;
	LegacyFormat sourceFormat = LegacyFormat::Unknown;
	std::uint32_t baseWidth = 0;
	std::uint32_t baseHeight = 0;
	std::uint32_t baseDepth = 1;
	std::uint32_t levelCount = 0;
	const MipLevelData *levels = nullptr;
	ConvertOptions options;
};

TargetFormatInfo Target_Format_Info(LegacyFormat format, bool supportsDepth24Stencil8 = false,
	bool hasColorKey = false, bool supportsPacked16 = false, bool supportsBlockCompression = true);
PixelFormat Target_Pixel_Format(LegacyFormat format, bool supportsDepth24Stencil8 = false, bool hasColorKey = false,
	bool supportsPacked16 = false, bool supportsBlockCompression = true);
bool Is_Packed16_Format(PixelFormat format);
bool Is_Premultiplied_Alpha(LegacyFormat format);
bool Is_Block_Compressed(LegacyFormat format);
bool Is_Block_Compressed(PixelFormat format);
bool Is_Depth_Format(LegacyFormat format);
bool Is_Depth_Format(PixelFormat format);
std::uint32_t Source_Bytes_Per_Element(LegacyFormat format);
std::uint32_t Pixel_Bytes_Per_Element(PixelFormat format);
std::uint32_t Mip_Extent(std::uint32_t baseExtent, std::uint32_t level);
std::uint32_t Mip_Level_Count(std::uint32_t width, std::uint32_t height, std::uint32_t depth = 1);
bool Is_Valid_Block_Region(const TextureRegion &region, std::uint32_t levelWidth, std::uint32_t levelHeight);
SubresourceLayout Compute_Source_Layout(LegacyFormat format, std::uint32_t width, std::uint32_t height,
	std::uint32_t depth = 1);
SubresourceLayout Compute_Destination_Layout(PixelFormat format, std::uint32_t width, std::uint32_t height,
	std::uint32_t depth = 1);
bool Convert_Subresource(const ConvertSubresourceDesc &desc);
bool Convert_Mip_Chain(const ConvertMipChainDesc &desc);
}
