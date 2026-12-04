#include <gtest/gtest.h>

#include "RenderTextureFormat.h"

#include <array>
#include <cstdint>
#include <string>

namespace
{
using namespace Render;

TEST(RenderTextureFormatTest, MapsEveryConcreteWW3DFormatValue)
{
	struct ExpectedEntry
	{
		WW3DFormatCode code;
		LegacyFormat legacy;
		PixelFormat target;
	};

	const std::array<ExpectedEntry, 24> table = {{
		{WW3DFormatCode::R8G8B8, LegacyFormat::R8G8B8, PixelFormat::BGRX8},
		{WW3DFormatCode::A8R8G8B8, LegacyFormat::A8R8G8B8, PixelFormat::BGRA8},
		{WW3DFormatCode::X8R8G8B8, LegacyFormat::X8R8G8B8, PixelFormat::BGRX8},
		{WW3DFormatCode::R5G6B5, LegacyFormat::R5G6B5, PixelFormat::BGRX8},
		{WW3DFormatCode::X1R5G5B5, LegacyFormat::X1R5G5B5, PixelFormat::BGRX8},
		{WW3DFormatCode::A1R5G5B5, LegacyFormat::A1R5G5B5, PixelFormat::BGRA8},
		{WW3DFormatCode::A4R4G4B4, LegacyFormat::A4R4G4B4, PixelFormat::BGRA8},
		{WW3DFormatCode::R3G3B2, LegacyFormat::R3G3B2, PixelFormat::BGRX8},
		{WW3DFormatCode::A8, LegacyFormat::A8, PixelFormat::A8},
		{WW3DFormatCode::A8R3G3B2, LegacyFormat::A8R3G3B2, PixelFormat::BGRA8},
		{WW3DFormatCode::X4R4G4B4, LegacyFormat::X4R4G4B4, PixelFormat::BGRX8},
		{WW3DFormatCode::A8P8, LegacyFormat::A8P8, PixelFormat::BGRA8},
		{WW3DFormatCode::P8, LegacyFormat::P8, PixelFormat::BGRA8},
		{WW3DFormatCode::L8, LegacyFormat::L8, PixelFormat::BGRX8},
		{WW3DFormatCode::A8L8, LegacyFormat::A8L8, PixelFormat::BGRA8},
		{WW3DFormatCode::A4L4, LegacyFormat::A4L4, PixelFormat::BGRA8},
		{WW3DFormatCode::U8V8, LegacyFormat::V8U8, PixelFormat::RG8Snorm},
		{WW3DFormatCode::L6V5U5, LegacyFormat::L6V5U5, PixelFormat::RGBA8Snorm},
		{WW3DFormatCode::X8L8V8U8, LegacyFormat::X8L8V8U8, PixelFormat::RGBA8Snorm},
		{WW3DFormatCode::DXT1, LegacyFormat::DXT1, PixelFormat::BC1},
		{WW3DFormatCode::DXT2, LegacyFormat::DXT2, PixelFormat::BC2},
		{WW3DFormatCode::DXT3, LegacyFormat::DXT3, PixelFormat::BC2},
		{WW3DFormatCode::DXT4, LegacyFormat::DXT4, PixelFormat::BC3},
		{WW3DFormatCode::DXT5, LegacyFormat::DXT5, PixelFormat::BC3}
	}};

	ASSERT_EQ(table.size() + 1, static_cast<std::size_t>(WW3DFormatCode::Count));

	for (const auto &entry : table)
	{
		const LegacyFormatMapping mapped = Map_WW3D_Format_Code(entry.code);
		EXPECT_TRUE(mapped.ok());
		EXPECT_TRUE(static_cast<bool>(mapped));
		EXPECT_EQ(mapped.status, FormatMappingStatus::Mapped);
		EXPECT_EQ(mapped.format, entry.legacy);
		EXPECT_EQ(mapped.rawValue, static_cast<std::int32_t>(entry.code));
		EXPECT_EQ(Target_Pixel_Format(mapped.format), entry.target);
		EXPECT_TRUE(Describe_Format_Mapping_Error(mapped, false).empty());
		EXPECT_STRNE(Legacy_Format_Name(mapped.format), "Unknown");
	}
}

TEST(RenderTextureFormatTest, MapsEveryConcreteWW3DZFormatValue)
{
	struct ExpectedZEntry
	{
		WW3DZFormatCode code;
		LegacyFormat legacy;
		PixelFormat targetNoD24;
		PixelFormat targetWithD24;
	};

	const std::array<ExpectedZEntry, 7> table = {{
		{WW3DZFormatCode::D16Lockable, LegacyFormat::D16, PixelFormat::Depth16, PixelFormat::Depth16},
		{WW3DZFormatCode::D32, LegacyFormat::D32, PixelFormat::Depth32Float, PixelFormat::Depth32Float},
		{WW3DZFormatCode::D15S1, LegacyFormat::D15S1, PixelFormat::Depth32FloatStencil8, PixelFormat::Depth24Stencil8},
		{WW3DZFormatCode::D24S8, LegacyFormat::D24S8, PixelFormat::Depth32FloatStencil8, PixelFormat::Depth24Stencil8},
		{WW3DZFormatCode::D16, LegacyFormat::D16, PixelFormat::Depth16, PixelFormat::Depth16},
		{WW3DZFormatCode::D24X8, LegacyFormat::D24X8, PixelFormat::Depth32FloatStencil8, PixelFormat::Depth24Stencil8},
		{WW3DZFormatCode::D24X4S4, LegacyFormat::D24X4S4, PixelFormat::Depth32FloatStencil8, PixelFormat::Depth24Stencil8}
	}};

	ASSERT_EQ(table.size() + 1, static_cast<std::size_t>(WW3DZFormatCode::Count));

	for (const auto &entry : table)
	{
		const LegacyFormatMapping mapped = Map_WW3D_ZFormat_Code(entry.code);
		EXPECT_TRUE(mapped.ok());
		EXPECT_EQ(mapped.status, FormatMappingStatus::Mapped);
		EXPECT_EQ(mapped.format, entry.legacy);
		EXPECT_EQ(mapped.rawValue, static_cast<std::int32_t>(entry.code));
		EXPECT_TRUE(Is_Depth_Format(mapped.format));
		EXPECT_EQ(Target_Pixel_Format(mapped.format, false), entry.targetNoD24);
		EXPECT_EQ(Target_Pixel_Format(mapped.format, true), entry.targetWithD24);
		EXPECT_TRUE(Describe_Format_Mapping_Error(mapped, true).empty());
	}
}

TEST(RenderTextureFormatTest, ReportsUnknownAndOutOfRangeValuesWithoutGuessing)
{
	const LegacyFormatMapping colorUnknown = Map_WW3D_Format_Code(WW3DFormatCode::Unknown);
	EXPECT_FALSE(colorUnknown.ok());
	EXPECT_EQ(colorUnknown.format, LegacyFormat::Unknown);
	EXPECT_EQ(colorUnknown.status, FormatMappingStatus::ExplicitUnknown);
	EXPECT_EQ(colorUnknown.rawValue, 0);
	EXPECT_STREQ(Format_Mapping_Status_Name(colorUnknown.status), "ExplicitUnknown");
	EXPECT_NE(Describe_Format_Mapping_Error(colorUnknown, false).find("WW3DFormat"), std::string::npos);

	const LegacyFormatMapping zUnknown = Map_WW3D_ZFormat_Code(WW3DZFormatCode::Unknown);
	EXPECT_FALSE(zUnknown.ok());
	EXPECT_EQ(zUnknown.format, LegacyFormat::Unknown);
	EXPECT_EQ(zUnknown.status, FormatMappingStatus::ExplicitUnknown);
	EXPECT_EQ(zUnknown.rawValue, 0);
	EXPECT_NE(Describe_Format_Mapping_Error(zUnknown, true).find("WW3DZFormat"), std::string::npos);

	for (const std::int32_t badColor : {-1, static_cast<std::int32_t>(WW3DFormatCode::Count), 99, 1024})
	{
		const LegacyFormatMapping mapped = Map_WW3D_Format_Raw(badColor);
		EXPECT_FALSE(mapped.ok());
		EXPECT_EQ(mapped.format, LegacyFormat::Unknown);
		EXPECT_EQ(mapped.status, FormatMappingStatus::UnsupportedValue);
		EXPECT_EQ(mapped.rawValue, badColor);
		const std::string msg = Describe_Format_Mapping_Error(mapped, false);
		EXPECT_NE(msg.find(std::to_string(badColor)), std::string::npos);
	}

	for (const std::int32_t badZ : {-2, static_cast<std::int32_t>(WW3DZFormatCode::Count), 42})
	{
		const LegacyFormatMapping mapped = Map_WW3D_ZFormat_Raw(badZ);
		EXPECT_FALSE(mapped.ok());
		EXPECT_EQ(mapped.format, LegacyFormat::Unknown);
		EXPECT_EQ(mapped.status, FormatMappingStatus::UnsupportedValue);
		EXPECT_EQ(mapped.rawValue, badZ);
		const std::string msg = Describe_Format_Mapping_Error(mapped, true);
		EXPECT_NE(msg.find(std::to_string(badZ)), std::string::npos);
	}
}
}
