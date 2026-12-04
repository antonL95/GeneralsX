#include "RenderTextureFormat.h"

namespace Render
{
LegacyFormatMapping Map_WW3D_Format_Raw(std::int32_t rawFormat)
{
	switch (rawFormat)
	{
	case static_cast<std::int32_t>(WW3DFormatCode::Unknown):
		return {LegacyFormat::Unknown, FormatMappingStatus::ExplicitUnknown, rawFormat};
	case static_cast<std::int32_t>(WW3DFormatCode::R8G8B8):
		return {LegacyFormat::R8G8B8, FormatMappingStatus::Mapped, rawFormat};
	case static_cast<std::int32_t>(WW3DFormatCode::A8R8G8B8):
		return {LegacyFormat::A8R8G8B8, FormatMappingStatus::Mapped, rawFormat};
	case static_cast<std::int32_t>(WW3DFormatCode::X8R8G8B8):
		return {LegacyFormat::X8R8G8B8, FormatMappingStatus::Mapped, rawFormat};
	case static_cast<std::int32_t>(WW3DFormatCode::R5G6B5):
		return {LegacyFormat::R5G6B5, FormatMappingStatus::Mapped, rawFormat};
	case static_cast<std::int32_t>(WW3DFormatCode::X1R5G5B5):
		return {LegacyFormat::X1R5G5B5, FormatMappingStatus::Mapped, rawFormat};
	case static_cast<std::int32_t>(WW3DFormatCode::A1R5G5B5):
		return {LegacyFormat::A1R5G5B5, FormatMappingStatus::Mapped, rawFormat};
	case static_cast<std::int32_t>(WW3DFormatCode::A4R4G4B4):
		return {LegacyFormat::A4R4G4B4, FormatMappingStatus::Mapped, rawFormat};
	case static_cast<std::int32_t>(WW3DFormatCode::R3G3B2):
		return {LegacyFormat::R3G3B2, FormatMappingStatus::Mapped, rawFormat};
	case static_cast<std::int32_t>(WW3DFormatCode::A8):
		return {LegacyFormat::A8, FormatMappingStatus::Mapped, rawFormat};
	case static_cast<std::int32_t>(WW3DFormatCode::A8R3G3B2):
		return {LegacyFormat::A8R3G3B2, FormatMappingStatus::Mapped, rawFormat};
	case static_cast<std::int32_t>(WW3DFormatCode::X4R4G4B4):
		return {LegacyFormat::X4R4G4B4, FormatMappingStatus::Mapped, rawFormat};
	case static_cast<std::int32_t>(WW3DFormatCode::A8P8):
		return {LegacyFormat::A8P8, FormatMappingStatus::Mapped, rawFormat};
	case static_cast<std::int32_t>(WW3DFormatCode::P8):
		return {LegacyFormat::P8, FormatMappingStatus::Mapped, rawFormat};
	case static_cast<std::int32_t>(WW3DFormatCode::L8):
		return {LegacyFormat::L8, FormatMappingStatus::Mapped, rawFormat};
	case static_cast<std::int32_t>(WW3DFormatCode::A8L8):
		return {LegacyFormat::A8L8, FormatMappingStatus::Mapped, rawFormat};
	case static_cast<std::int32_t>(WW3DFormatCode::A4L4):
		return {LegacyFormat::A4L4, FormatMappingStatus::Mapped, rawFormat};
	case static_cast<std::int32_t>(WW3DFormatCode::U8V8):
		return {LegacyFormat::V8U8, FormatMappingStatus::Mapped, rawFormat};
	case static_cast<std::int32_t>(WW3DFormatCode::L6V5U5):
		return {LegacyFormat::L6V5U5, FormatMappingStatus::Mapped, rawFormat};
	case static_cast<std::int32_t>(WW3DFormatCode::X8L8V8U8):
		return {LegacyFormat::X8L8V8U8, FormatMappingStatus::Mapped, rawFormat};
	case static_cast<std::int32_t>(WW3DFormatCode::DXT1):
		return {LegacyFormat::DXT1, FormatMappingStatus::Mapped, rawFormat};
	case static_cast<std::int32_t>(WW3DFormatCode::DXT2):
		return {LegacyFormat::DXT2, FormatMappingStatus::Mapped, rawFormat};
	case static_cast<std::int32_t>(WW3DFormatCode::DXT3):
		return {LegacyFormat::DXT3, FormatMappingStatus::Mapped, rawFormat};
	case static_cast<std::int32_t>(WW3DFormatCode::DXT4):
		return {LegacyFormat::DXT4, FormatMappingStatus::Mapped, rawFormat};
	case static_cast<std::int32_t>(WW3DFormatCode::DXT5):
		return {LegacyFormat::DXT5, FormatMappingStatus::Mapped, rawFormat};
	default:
		return {LegacyFormat::Unknown, FormatMappingStatus::UnsupportedValue, rawFormat};
	}
}

LegacyFormatMapping Map_WW3D_Format_Code(WW3DFormatCode code)
{
	return Map_WW3D_Format_Raw(static_cast<std::int32_t>(code));
}

LegacyFormatMapping Map_WW3D_ZFormat_Raw(std::int32_t rawZFormat)
{
	switch (rawZFormat)
	{
	case static_cast<std::int32_t>(WW3DZFormatCode::Unknown):
		return {LegacyFormat::Unknown, FormatMappingStatus::ExplicitUnknown, rawZFormat};
	case static_cast<std::int32_t>(WW3DZFormatCode::D16Lockable):
		return {LegacyFormat::D16, FormatMappingStatus::Mapped, rawZFormat};
	case static_cast<std::int32_t>(WW3DZFormatCode::D32):
		return {LegacyFormat::D32, FormatMappingStatus::Mapped, rawZFormat};
	case static_cast<std::int32_t>(WW3DZFormatCode::D15S1):
		return {LegacyFormat::D15S1, FormatMappingStatus::Mapped, rawZFormat};
	case static_cast<std::int32_t>(WW3DZFormatCode::D24S8):
		return {LegacyFormat::D24S8, FormatMappingStatus::Mapped, rawZFormat};
	case static_cast<std::int32_t>(WW3DZFormatCode::D16):
		return {LegacyFormat::D16, FormatMappingStatus::Mapped, rawZFormat};
	case static_cast<std::int32_t>(WW3DZFormatCode::D24X8):
		return {LegacyFormat::D24X8, FormatMappingStatus::Mapped, rawZFormat};
	case static_cast<std::int32_t>(WW3DZFormatCode::D24X4S4):
		return {LegacyFormat::D24X4S4, FormatMappingStatus::Mapped, rawZFormat};
	default:
		return {LegacyFormat::Unknown, FormatMappingStatus::UnsupportedValue, rawZFormat};
	}
}

LegacyFormatMapping Map_WW3D_ZFormat_Code(WW3DZFormatCode code)
{
	return Map_WW3D_ZFormat_Raw(static_cast<std::int32_t>(code));
}

const char *Format_Mapping_Status_Name(FormatMappingStatus status)
{
	switch (status)
	{
	case FormatMappingStatus::Mapped:
		return "Mapped";
	case FormatMappingStatus::ExplicitUnknown:
		return "ExplicitUnknown";
	case FormatMappingStatus::UnsupportedValue:
		return "UnsupportedValue";
	}
	return "UnsupportedValue";
}

const char *Legacy_Format_Name(LegacyFormat format)
{
	switch (format)
	{
	case LegacyFormat::Unknown:
		return "Unknown";
	case LegacyFormat::R8G8B8:
		return "R8G8B8";
	case LegacyFormat::A8R8G8B8:
		return "A8R8G8B8";
	case LegacyFormat::X8R8G8B8:
		return "X8R8G8B8";
	case LegacyFormat::R5G6B5:
		return "R5G6B5";
	case LegacyFormat::X1R5G5B5:
		return "X1R5G5B5";
	case LegacyFormat::A1R5G5B5:
		return "A1R5G5B5";
	case LegacyFormat::A4R4G4B4:
		return "A4R4G4B4";
	case LegacyFormat::R3G3B2:
		return "R3G3B2";
	case LegacyFormat::A8:
		return "A8";
	case LegacyFormat::A8R3G3B2:
		return "A8R3G3B2";
	case LegacyFormat::X4R4G4B4:
		return "X4R4G4B4";
	case LegacyFormat::A8P8:
		return "A8P8";
	case LegacyFormat::P8:
		return "P8";
	case LegacyFormat::L8:
		return "L8";
	case LegacyFormat::A8L8:
		return "A8L8";
	case LegacyFormat::A4L4:
		return "A4L4";
	case LegacyFormat::V8U8:
		return "V8U8";
	case LegacyFormat::L6V5U5:
		return "L6V5U5";
	case LegacyFormat::X8L8V8U8:
		return "X8L8V8U8";
	case LegacyFormat::DXT1:
		return "DXT1";
	case LegacyFormat::DXT2:
		return "DXT2";
	case LegacyFormat::DXT3:
		return "DXT3";
	case LegacyFormat::DXT4:
		return "DXT4";
	case LegacyFormat::DXT5:
		return "DXT5";
	case LegacyFormat::R32Float:
		return "R32Float";
	case LegacyFormat::D16:
		return "D16";
	case LegacyFormat::D24S8:
		return "D24S8";
	case LegacyFormat::D24X8:
		return "D24X8";
	case LegacyFormat::D24X4S4:
		return "D24X4S4";
	case LegacyFormat::D15S1:
		return "D15S1";
	case LegacyFormat::D32:
		return "D32";
	}
	return "Unknown";
}

std::string Describe_Format_Mapping_Error(const LegacyFormatMapping &mapping, bool depthFormat)
{
	if (mapping.ok())
		return {};
	const char *enumName = depthFormat ? "WW3DZFormat" : "WW3DFormat";
	if (mapping.status == FormatMappingStatus::ExplicitUnknown)
		return std::string(enumName) + " is explicitly unknown (0)";
	return std::string("Unsupported ") + enumName + " value (" + std::to_string(mapping.rawValue) + ")";
}
}
