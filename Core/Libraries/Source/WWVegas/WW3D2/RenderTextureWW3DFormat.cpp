#include "RenderTextureWW3DFormat.h"

namespace Render
{
static_assert(static_cast<std::int32_t>(WW3D_FORMAT_UNKNOWN) == static_cast<std::int32_t>(WW3DFormatCode::Unknown));
static_assert(static_cast<std::int32_t>(WW3D_FORMAT_R8G8B8) == static_cast<std::int32_t>(WW3DFormatCode::R8G8B8));
static_assert(static_cast<std::int32_t>(WW3D_FORMAT_A8R8G8B8) == static_cast<std::int32_t>(WW3DFormatCode::A8R8G8B8));
static_assert(static_cast<std::int32_t>(WW3D_FORMAT_X8R8G8B8) == static_cast<std::int32_t>(WW3DFormatCode::X8R8G8B8));
static_assert(static_cast<std::int32_t>(WW3D_FORMAT_R5G6B5) == static_cast<std::int32_t>(WW3DFormatCode::R5G6B5));
static_assert(static_cast<std::int32_t>(WW3D_FORMAT_X1R5G5B5) == static_cast<std::int32_t>(WW3DFormatCode::X1R5G5B5));
static_assert(static_cast<std::int32_t>(WW3D_FORMAT_A1R5G5B5) == static_cast<std::int32_t>(WW3DFormatCode::A1R5G5B5));
static_assert(static_cast<std::int32_t>(WW3D_FORMAT_A4R4G4B4) == static_cast<std::int32_t>(WW3DFormatCode::A4R4G4B4));
static_assert(static_cast<std::int32_t>(WW3D_FORMAT_R3G3B2) == static_cast<std::int32_t>(WW3DFormatCode::R3G3B2));
static_assert(static_cast<std::int32_t>(WW3D_FORMAT_A8) == static_cast<std::int32_t>(WW3DFormatCode::A8));
static_assert(static_cast<std::int32_t>(WW3D_FORMAT_A8R3G3B2) == static_cast<std::int32_t>(WW3DFormatCode::A8R3G3B2));
static_assert(static_cast<std::int32_t>(WW3D_FORMAT_X4R4G4B4) == static_cast<std::int32_t>(WW3DFormatCode::X4R4G4B4));
static_assert(static_cast<std::int32_t>(WW3D_FORMAT_A8P8) == static_cast<std::int32_t>(WW3DFormatCode::A8P8));
static_assert(static_cast<std::int32_t>(WW3D_FORMAT_P8) == static_cast<std::int32_t>(WW3DFormatCode::P8));
static_assert(static_cast<std::int32_t>(WW3D_FORMAT_L8) == static_cast<std::int32_t>(WW3DFormatCode::L8));
static_assert(static_cast<std::int32_t>(WW3D_FORMAT_A8L8) == static_cast<std::int32_t>(WW3DFormatCode::A8L8));
static_assert(static_cast<std::int32_t>(WW3D_FORMAT_A4L4) == static_cast<std::int32_t>(WW3DFormatCode::A4L4));
static_assert(static_cast<std::int32_t>(WW3D_FORMAT_U8V8) == static_cast<std::int32_t>(WW3DFormatCode::U8V8));
static_assert(static_cast<std::int32_t>(WW3D_FORMAT_L6V5U5) == static_cast<std::int32_t>(WW3DFormatCode::L6V5U5));
static_assert(static_cast<std::int32_t>(WW3D_FORMAT_X8L8V8U8) == static_cast<std::int32_t>(WW3DFormatCode::X8L8V8U8));
static_assert(static_cast<std::int32_t>(WW3D_FORMAT_DXT1) == static_cast<std::int32_t>(WW3DFormatCode::DXT1));
static_assert(static_cast<std::int32_t>(WW3D_FORMAT_DXT2) == static_cast<std::int32_t>(WW3DFormatCode::DXT2));
static_assert(static_cast<std::int32_t>(WW3D_FORMAT_DXT3) == static_cast<std::int32_t>(WW3DFormatCode::DXT3));
static_assert(static_cast<std::int32_t>(WW3D_FORMAT_DXT4) == static_cast<std::int32_t>(WW3DFormatCode::DXT4));
static_assert(static_cast<std::int32_t>(WW3D_FORMAT_DXT5) == static_cast<std::int32_t>(WW3DFormatCode::DXT5));
static_assert(static_cast<std::int32_t>(WW3D_FORMAT_COUNT) == static_cast<std::int32_t>(WW3DFormatCode::Count));

static_assert(static_cast<std::int32_t>(WW3D_ZFORMAT_UNKNOWN) == static_cast<std::int32_t>(WW3DZFormatCode::Unknown));
static_assert(static_cast<std::int32_t>(WW3D_ZFORMAT_D16_LOCKABLE) == static_cast<std::int32_t>(WW3DZFormatCode::D16Lockable));
static_assert(static_cast<std::int32_t>(WW3D_ZFORMAT_D32) == static_cast<std::int32_t>(WW3DZFormatCode::D32));
static_assert(static_cast<std::int32_t>(WW3D_ZFORMAT_D15S1) == static_cast<std::int32_t>(WW3DZFormatCode::D15S1));
static_assert(static_cast<std::int32_t>(WW3D_ZFORMAT_D24S8) == static_cast<std::int32_t>(WW3DZFormatCode::D24S8));
static_assert(static_cast<std::int32_t>(WW3D_ZFORMAT_D16) == static_cast<std::int32_t>(WW3DZFormatCode::D16));
static_assert(static_cast<std::int32_t>(WW3D_ZFORMAT_D24X8) == static_cast<std::int32_t>(WW3DZFormatCode::D24X8));
static_assert(static_cast<std::int32_t>(WW3D_ZFORMAT_D24X4S4) == static_cast<std::int32_t>(WW3DZFormatCode::D24X4S4));
static_assert(static_cast<std::int32_t>(WW3D_ZFORMAT_COUNT) == static_cast<std::int32_t>(WW3DZFormatCode::Count));

LegacyFormatMapping Map_WW3D_Format(WW3DFormat format)
{
	return Map_WW3D_Format_Raw(static_cast<std::int32_t>(format));
}

LegacyFormatMapping Map_WW3D_ZFormat(WW3DZFormat format)
{
	return Map_WW3D_ZFormat_Raw(static_cast<std::int32_t>(format));
}
}
