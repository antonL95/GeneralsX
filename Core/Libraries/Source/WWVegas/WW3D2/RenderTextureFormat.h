#pragma once

#include "RenderTextureConvert.h"

#include <cstdint>
#include <string>

namespace Render
{
enum class WW3DFormatCode : std::int32_t
{
	Unknown = 0,
	R8G8B8 = 1,
	A8R8G8B8 = 2,
	X8R8G8B8 = 3,
	R5G6B5 = 4,
	X1R5G5B5 = 5,
	A1R5G5B5 = 6,
	A4R4G4B4 = 7,
	R3G3B2 = 8,
	A8 = 9,
	A8R3G3B2 = 10,
	X4R4G4B4 = 11,
	A8P8 = 12,
	P8 = 13,
	L8 = 14,
	A8L8 = 15,
	A4L4 = 16,
	U8V8 = 17,
	L6V5U5 = 18,
	X8L8V8U8 = 19,
	DXT1 = 20,
	DXT2 = 21,
	DXT3 = 22,
	DXT4 = 23,
	DXT5 = 24,
	Count = 25
};

enum class WW3DZFormatCode : std::int32_t
{
	Unknown = 0,
	D16Lockable = 1,
	D32 = 2,
	D15S1 = 3,
	D24S8 = 4,
	D16 = 5,
	D24X8 = 6,
	D24X4S4 = 7,
	Count = 8
};

enum class FormatMappingStatus : std::uint8_t
{
	Mapped,
	ExplicitUnknown,
	UnsupportedValue
};

struct LegacyFormatMapping
{
	LegacyFormat format = LegacyFormat::Unknown;
	FormatMappingStatus status = FormatMappingStatus::UnsupportedValue;
	std::int32_t rawValue = 0;

	constexpr bool ok() const { return status == FormatMappingStatus::Mapped; }
	explicit constexpr operator bool() const { return ok(); }
};

LegacyFormatMapping Map_WW3D_Format_Raw(std::int32_t rawFormat);
LegacyFormatMapping Map_WW3D_Format_Code(WW3DFormatCode code);
LegacyFormatMapping Map_WW3D_ZFormat_Raw(std::int32_t rawZFormat);
LegacyFormatMapping Map_WW3D_ZFormat_Code(WW3DZFormatCode code);

const char *Format_Mapping_Status_Name(FormatMappingStatus status);
const char *Legacy_Format_Name(LegacyFormat format);
std::string Describe_Format_Mapping_Error(const LegacyFormatMapping &mapping, bool depthFormat);
}
