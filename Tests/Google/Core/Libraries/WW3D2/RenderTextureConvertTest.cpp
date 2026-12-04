#include <gtest/gtest.h>

#include "RenderTextureConvert.h"

#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

namespace
{
using namespace Render;

std::uint16_t Pack_R5G6B5(std::uint8_t r5, std::uint8_t g6, std::uint8_t b5)
{
	return static_cast<std::uint16_t>(((r5 & 0x1Fu) << 11) | ((g6 & 0x3Fu) << 5) | (b5 & 0x1Fu));
}

std::uint16_t Pack_A1R5G5B5(std::uint8_t a1, std::uint8_t r5, std::uint8_t g5, std::uint8_t b5)
{
	return static_cast<std::uint16_t>(((a1 & 0x1u) << 15) | ((r5 & 0x1Fu) << 10) | ((g5 & 0x1Fu) << 5) | (b5 & 0x1Fu));
}

std::uint16_t Pack_A4R4G4B4(std::uint8_t a4, std::uint8_t r4, std::uint8_t g4, std::uint8_t b4)
{
	return static_cast<std::uint16_t>(((a4 & 0xFu) << 12) | ((r4 & 0xFu) << 8) | ((g4 & 0xFu) << 4) | (b4 & 0xFu));
}

std::uint16_t Pack_L6V5U5(std::uint8_t l6, std::int8_t v5, std::int8_t u5)
{
	return static_cast<std::uint16_t>(((l6 & 0x3Fu) << 10) | ((static_cast<std::uint32_t>(v5) & 0x1Fu) << 5) |
		(static_cast<std::uint32_t>(u5) & 0x1Fu));
}

void Write_U16_LE(std::uint8_t *dst, std::uint16_t value)
{
	dst[0] = static_cast<std::uint8_t>(value & 0xFFu);
	dst[1] = static_cast<std::uint8_t>((value >> 8) & 0xFFu);
}

TEST(RenderTextureConvertTest, TargetFormatMappingMatchesLayerSpec)
{
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::A8R8G8B8), PixelFormat::BGRA8);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::X8R8G8B8), PixelFormat::BGRX8);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::R8G8B8), PixelFormat::BGRX8);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::R5G6B5), PixelFormat::BGRX8);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::X1R5G5B5), PixelFormat::BGRX8);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::X4R4G4B4), PixelFormat::BGRX8);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::R3G3B2), PixelFormat::BGRX8);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::A1R5G5B5), PixelFormat::BGRA8);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::A4R4G4B4), PixelFormat::BGRA8);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::A8R3G3B2), PixelFormat::BGRA8);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::L8), PixelFormat::BGRX8);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::A8L8), PixelFormat::BGRA8);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::A4L4), PixelFormat::BGRA8);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::A8), PixelFormat::A8);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::P8), PixelFormat::BGRA8);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::A8P8), PixelFormat::BGRA8);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::DXT1), PixelFormat::BC1);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::DXT2), PixelFormat::BC2);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::DXT3), PixelFormat::BC2);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::DXT4), PixelFormat::BC3);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::DXT5), PixelFormat::BC3);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::V8U8), PixelFormat::RG8Snorm);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::X8L8V8U8), PixelFormat::RGBA8Snorm);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::L6V5U5), PixelFormat::RGBA8Snorm);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::R32Float), PixelFormat::R32Float);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::D16), PixelFormat::Depth16);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::D32), PixelFormat::Depth32Float);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::D24S8, false), PixelFormat::Depth32FloatStencil8);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::D24S8, true), PixelFormat::Depth24Stencil8);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::D24X8, false), PixelFormat::Depth32FloatStencil8);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::D24X4S4, true), PixelFormat::Depth24Stencil8);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::D15S1, false), PixelFormat::Depth32FloatStencil8);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::Unknown), PixelFormat::Undefined);

	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::R5G6B5, false, true), PixelFormat::BGRA8);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::L8, false, true), PixelFormat::BGRA8);
	EXPECT_EQ(Target_Pixel_Format(LegacyFormat::X8R8G8B8, false, true), PixelFormat::BGRA8);

	const TargetFormatInfo dxt2Info = Target_Format_Info(LegacyFormat::DXT2);
	EXPECT_EQ(dxt2Info.format, PixelFormat::BC2);
	EXPECT_TRUE(dxt2Info.premultipliedAlpha);

	const TargetFormatInfo dxt4Info = Target_Format_Info(LegacyFormat::DXT4);
	EXPECT_EQ(dxt4Info.format, PixelFormat::BC3);
	EXPECT_TRUE(dxt4Info.premultipliedAlpha);

	const TargetFormatInfo dxt3Info = Target_Format_Info(LegacyFormat::DXT3);
	EXPECT_EQ(dxt3Info.format, PixelFormat::BC2);
	EXPECT_FALSE(dxt3Info.premultipliedAlpha);

	const TargetFormatInfo dxt5Info = Target_Format_Info(LegacyFormat::DXT5);
	EXPECT_EQ(dxt5Info.format, PixelFormat::BC3);
	EXPECT_FALSE(dxt5Info.premultipliedAlpha);
	EXPECT_FALSE(Is_Premultiplied_Alpha(LegacyFormat::DXT1));
	EXPECT_FALSE(Is_Premultiplied_Alpha(LegacyFormat::A8R8G8B8));
}

TEST(RenderTextureConvertTest, LayoutMipExtentsAndBlockRegionValidation)
{
	EXPECT_EQ(Mip_Extent(0, 0), 0u);
	EXPECT_EQ(Mip_Extent(7, 0), 7u);
	EXPECT_EQ(Mip_Extent(7, 1), 3u);
	EXPECT_EQ(Mip_Extent(7, 2), 1u);
	EXPECT_EQ(Mip_Extent(7, 3), 1u);
	EXPECT_EQ(Mip_Extent(7, 35), 1u);

	EXPECT_EQ(Mip_Level_Count(0, 0, 0), 0u);
	EXPECT_EQ(Mip_Level_Count(1, 1, 1), 1u);
	EXPECT_EQ(Mip_Level_Count(7, 5, 3), 3u);
	EXPECT_EQ(Mip_Level_Count(16, 4, 1), 5u);

	const SubresourceLayout dxt1One = Compute_Source_Layout(LegacyFormat::DXT1, 1, 1, 1);
	EXPECT_EQ(dxt1One.rowBytes, 8u);
	EXPECT_EQ(dxt1One.rowCount, 1u);
	EXPECT_EQ(dxt1One.sliceBytes, 8u);
	EXPECT_EQ(dxt1One.totalBytes, 8u);

	const SubresourceLayout dxt5Odd = Compute_Source_Layout(LegacyFormat::DXT5, 5, 6, 2);
	EXPECT_EQ(dxt5Odd.rowBytes, 32u);
	EXPECT_EQ(dxt5Odd.rowCount, 2u);
	EXPECT_EQ(dxt5Odd.sliceBytes, 64u);
	EXPECT_EQ(dxt5Odd.totalBytes, 128u);

	const SubresourceLayout bc3Odd = Compute_Destination_Layout(PixelFormat::BC3, 5, 6, 2);
	EXPECT_EQ(bc3Odd.totalBytes, dxt5Odd.totalBytes);

	TextureRegion fullOdd{0, 0, 0, 0, 0, 5, 3, 1};
	EXPECT_TRUE(Is_Valid_Block_Region(fullOdd, 5, 3));

	TextureRegion alignedSub{0, 0, 4, 4, 0, 4, 4, 1};
	EXPECT_TRUE(Is_Valid_Block_Region(alignedSub, 16, 16));

	TextureRegion edgeSub{0, 0, 4, 0, 0, 3, 4, 1};
	EXPECT_TRUE(Is_Valid_Block_Region(edgeSub, 7, 8));

	TextureRegion unalignedOrigin{0, 0, 2, 0, 0, 4, 4, 1};
	EXPECT_FALSE(Is_Valid_Block_Region(unalignedOrigin, 16, 16));

	TextureRegion unalignedMidWidth{0, 0, 0, 0, 0, 5, 4, 1};
	EXPECT_FALSE(Is_Valid_Block_Region(unalignedMidWidth, 16, 16));

	TextureRegion outOfBounds{0, 0, 4, 0, 0, 8, 4, 1};
	EXPECT_FALSE(Is_Valid_Block_Region(outOfBounds, 8, 8));
}

TEST(RenderTextureConvertTest, Uncompressed32And24BitFormats)
{
	const std::array<std::uint8_t, 8> srcArgb = {0x11, 0x22, 0x33, 0x00, 0x44, 0x55, 0x66, 0x80};
	std::array<std::uint8_t, 8> dst{};
	ConvertSubresourceDesc desc;
	desc.sourceFormat = LegacyFormat::A8R8G8B8;
	desc.width = 2;
	desc.height = 1;
	desc.source = srcArgb.data();
	desc.destination = dst.data();
	ASSERT_TRUE(Convert_Subresource(desc));
	EXPECT_EQ(dst, srcArgb);

	desc.sourceFormat = LegacyFormat::X8R8G8B8;
	ASSERT_TRUE(Convert_Subresource(desc));
	const std::array<std::uint8_t, 8> expectedXrgb = {0x11, 0x22, 0x33, 0xFF, 0x44, 0x55, 0x66, 0xFF};
	EXPECT_EQ(dst, expectedXrgb);

	const std::array<std::uint8_t, 6> srcRgb24 = {0x10, 0x20, 0x30, 0xA0, 0xB0, 0xC0};
	desc.sourceFormat = LegacyFormat::R8G8B8;
	desc.source = srcRgb24.data();
	ASSERT_TRUE(Convert_Subresource(desc));
	const std::array<std::uint8_t, 8> expectedRgb24 = {0x10, 0x20, 0x30, 0xFF, 0xA0, 0xB0, 0xC0, 0xFF};
	EXPECT_EQ(dst, expectedRgb24);
}

TEST(RenderTextureConvertTest, Packed16And8BitColorFormats)
{
	std::array<std::uint8_t, 8> src16{};
	Write_U16_LE(&src16[0], Pack_R5G6B5(0, 0, 0));
	Write_U16_LE(&src16[2], Pack_R5G6B5(31, 63, 31));
	Write_U16_LE(&src16[4], Pack_R5G6B5(16, 32, 8));
	Write_U16_LE(&src16[6], Pack_R5G6B5(31, 0, 0));

	std::array<std::uint8_t, 16> dst{};
	ConvertSubresourceDesc desc;
	desc.sourceFormat = LegacyFormat::R5G6B5;
	desc.width = 4;
	desc.height = 1;
	desc.source = src16.data();
	desc.destination = dst.data();
	ASSERT_TRUE(Convert_Subresource(desc));
	const std::array<std::uint8_t, 16> expected565 = {
		0x00, 0x00, 0x00, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0x42, 0x82, 0x84, 0xFF,
		0x00, 0x00, 0xFF, 0xFF
	};
	EXPECT_EQ(dst, expected565);

	Write_U16_LE(&src16[0], Pack_A1R5G5B5(0, 0, 0, 0));
	Write_U16_LE(&src16[2], Pack_A1R5G5B5(1, 31, 31, 31));
	Write_U16_LE(&src16[4], Pack_A1R5G5B5(0, 31, 0, 16));
	Write_U16_LE(&src16[6], Pack_A1R5G5B5(1, 0, 16, 0));
	desc.sourceFormat = LegacyFormat::A1R5G5B5;
	ASSERT_TRUE(Convert_Subresource(desc));
	const std::array<std::uint8_t, 16> expectedA1555 = {
		0x00, 0x00, 0x00, 0x00,
		0xFF, 0xFF, 0xFF, 0xFF,
		0x84, 0x00, 0xFF, 0x00,
		0x00, 0x84, 0x00, 0xFF
	};
	EXPECT_EQ(dst, expectedA1555);

	desc.sourceFormat = LegacyFormat::X1R5G5B5;
	ASSERT_TRUE(Convert_Subresource(desc));
	EXPECT_EQ(dst[3], 0xFF);
	EXPECT_EQ(dst[7], 0xFF);
	EXPECT_EQ(dst[11], 0xFF);
	EXPECT_EQ(dst[15], 0xFF);

	Write_U16_LE(&src16[0], Pack_A4R4G4B4(0x0, 0x0, 0x0, 0x0));
	Write_U16_LE(&src16[2], Pack_A4R4G4B4(0xF, 0xF, 0xF, 0xF));
	Write_U16_LE(&src16[4], Pack_A4R4G4B4(0x8, 0xA, 0x5, 0x1));
	Write_U16_LE(&src16[6], Pack_A4R4G4B4(0x0, 0x3, 0x7, 0xE));
	desc.sourceFormat = LegacyFormat::A4R4G4B4;
	ASSERT_TRUE(Convert_Subresource(desc));
	const std::array<std::uint8_t, 16> expectedA4444 = {
		0x00, 0x00, 0x00, 0x00,
		0xFF, 0xFF, 0xFF, 0xFF,
		0x11, 0x55, 0xAA, 0x88,
		0xEE, 0x77, 0x33, 0x00
	};
	EXPECT_EQ(dst, expectedA4444);

	desc.sourceFormat = LegacyFormat::X4R4G4B4;
	ASSERT_TRUE(Convert_Subresource(desc));
	EXPECT_EQ(dst[3], 0xFF);
	EXPECT_EQ(dst[11], 0xFF);
	EXPECT_EQ(dst[15], 0xFF);

	const std::array<std::uint8_t, 3> src332 = {0x00, 0xFF, static_cast<std::uint8_t>((5u << 5) | (3u << 2) | 2u)};
	std::array<std::uint8_t, 12> dst332{};
	desc.sourceFormat = LegacyFormat::R3G3B2;
	desc.width = 3;
	desc.source = src332.data();
	desc.destination = dst332.data();
	ASSERT_TRUE(Convert_Subresource(desc));
	const std::array<std::uint8_t, 12> expected332 = {
		0x00, 0x00, 0x00, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0xAA, 0x6D, 0xB6, 0xFF
	};
	EXPECT_EQ(dst332, expected332);

	std::array<std::uint8_t, 4> srcA8332{};
	Write_U16_LE(&srcA8332[0], static_cast<std::uint16_t>((0x00u << 8) | 0xFFu));
	Write_U16_LE(&srcA8332[2], static_cast<std::uint16_t>((0x7Au << 8) | ((5u << 5) | (3u << 2) | 2u)));
	std::array<std::uint8_t, 8> dstA8332{};
	desc.sourceFormat = LegacyFormat::A8R3G3B2;
	desc.width = 2;
	desc.source = srcA8332.data();
	desc.destination = dstA8332.data();
	ASSERT_TRUE(Convert_Subresource(desc));
	const std::array<std::uint8_t, 8> expectedA8332 = {
		0xFF, 0xFF, 0xFF, 0x00,
		0xAA, 0x6D, 0xB6, 0x7A
	};
	EXPECT_EQ(dstA8332, expectedA8332);
}

TEST(RenderTextureConvertTest, LuminanceAndAlphaFormats)
{
	const std::array<std::uint8_t, 3> srcL8 = {0x00, 0x7F, 0xFF};
	std::array<std::uint8_t, 12> dst{};
	ConvertSubresourceDesc desc;
	desc.sourceFormat = LegacyFormat::L8;
	desc.width = 3;
	desc.height = 1;
	desc.source = srcL8.data();
	desc.destination = dst.data();
	ASSERT_TRUE(Convert_Subresource(desc));
	const std::array<std::uint8_t, 12> expectedL8 = {
		0x00, 0x00, 0x00, 0xFF,
		0x7F, 0x7F, 0x7F, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF
	};
	EXPECT_EQ(dst, expectedL8);

	const std::array<std::uint8_t, 6> srcA8L8 = {0x10, 0x00, 0x80, 0x80, 0xFF, 0xFF};
	desc.sourceFormat = LegacyFormat::A8L8;
	desc.source = srcA8L8.data();
	ASSERT_TRUE(Convert_Subresource(desc));
	const std::array<std::uint8_t, 12> expectedA8L8 = {
		0x10, 0x10, 0x10, 0x00,
		0x80, 0x80, 0x80, 0x80,
		0xFF, 0xFF, 0xFF, 0xFF
	};
	EXPECT_EQ(dst, expectedA8L8);

	const std::array<std::uint8_t, 3> srcA4L4 = {0x00, 0x85, 0xFF};
	desc.sourceFormat = LegacyFormat::A4L4;
	desc.source = srcA4L4.data();
	ASSERT_TRUE(Convert_Subresource(desc));
	const std::array<std::uint8_t, 12> expectedA4L4 = {
		0x00, 0x00, 0x00, 0x00,
		0x55, 0x55, 0x55, 0x88,
		0xFF, 0xFF, 0xFF, 0xFF
	};
	EXPECT_EQ(dst, expectedA4L4);

	std::array<std::uint8_t, 3> dstA8{};
	desc.sourceFormat = LegacyFormat::A8;
	desc.source = srcL8.data();
	desc.destination = dstA8.data();
	ASSERT_TRUE(Convert_Subresource(desc));
	EXPECT_EQ(dstA8, srcL8);
}

TEST(RenderTextureConvertTest, PaletteFormatsAndOrders)
{
	const std::array<std::uint8_t, 12> palBgra = {
		0x10, 0x20, 0x30, 0x40,
		0xAA, 0xBB, 0xCC, 0xFF,
		0x01, 0x02, 0x03, 0x00
	};
	const std::array<std::uint8_t, 4> indices = {0, 1, 2, 5};
	std::array<std::uint8_t, 16> dst{};

	ConvertSubresourceDesc desc;
	desc.sourceFormat = LegacyFormat::P8;
	desc.width = 4;
	desc.height = 1;
	desc.source = indices.data();
	desc.destination = dst.data();
	desc.options.palette = {palBgra.data(), 3, 4, PaletteOrder::BGRA};
	ASSERT_TRUE(Convert_Subresource(desc));
	const std::array<std::uint8_t, 16> expectedP8 = {
		0x10, 0x20, 0x30, 0x40,
		0xAA, 0xBB, 0xCC, 0xFF,
		0x01, 0x02, 0x03, 0x00,
		0x00, 0x00, 0x00, 0x00
	};
	EXPECT_EQ(dst, expectedP8);

	const std::array<std::uint8_t, 4> palArgb = {0x99, 0x30, 0x20, 0x10};
	const std::array<std::uint8_t, 1> singleIndex = {0};
	std::array<std::uint8_t, 4> singleDst{};
	desc.width = 1;
	desc.source = singleIndex.data();
	desc.destination = singleDst.data();
	desc.options.palette = {palArgb.data(), 1, 4, PaletteOrder::ARGB};
	ASSERT_TRUE(Convert_Subresource(desc));
	const std::array<std::uint8_t, 4> expectedArgb = {0x10, 0x20, 0x30, 0x99};
	EXPECT_EQ(singleDst, expectedArgb);

	const std::array<std::uint8_t, 3> palRgb3 = {0x30, 0x20, 0x10};
	desc.options.palette = {palRgb3.data(), 1, 3, PaletteOrder::RGBA};
	ASSERT_TRUE(Convert_Subresource(desc));
	const std::array<std::uint8_t, 4> expectedRgb3 = {0x10, 0x20, 0x30, 0xFF};
	EXPECT_EQ(singleDst, expectedRgb3);

	const std::array<std::uint8_t, 4> srcA8P8 = {0, 0x22, 1, 0x00};
	std::array<std::uint8_t, 8> dstA8P8{};
	desc.sourceFormat = LegacyFormat::A8P8;
	desc.width = 2;
	desc.source = srcA8P8.data();
	desc.destination = dstA8P8.data();
	desc.options.palette = {palBgra.data(), 3, 4, PaletteOrder::BGRA};
	ASSERT_TRUE(Convert_Subresource(desc));
	const std::array<std::uint8_t, 8> expectedA8P8 = {
		0x10, 0x20, 0x30, 0x22,
		0xAA, 0xBB, 0xCC, 0x00
	};
	EXPECT_EQ(dstA8P8, expectedA8P8);
}

TEST(RenderTextureConvertTest, BumpAndFloatFormats)
{
	const std::array<std::uint8_t, 6> srcV8U8 = {
		static_cast<std::uint8_t>(static_cast<std::int8_t>(-128)),
		static_cast<std::uint8_t>(static_cast<std::int8_t>(127)),
		0x00, 0xFF, 0x40, 0xC0
	};
	std::array<std::uint8_t, 6> dstV8U8{};
	ConvertSubresourceDesc desc;
	desc.sourceFormat = LegacyFormat::V8U8;
	desc.width = 3;
	desc.height = 1;
	desc.source = srcV8U8.data();
	desc.destination = dstV8U8.data();
	ASSERT_TRUE(Convert_Subresource(desc));
	EXPECT_EQ(dstV8U8, srcV8U8);

	std::array<std::uint8_t, 6> srcL6V5U5{};
	Write_U16_LE(&srcL6V5U5[0], Pack_L6V5U5(0, -16, -16));
	Write_U16_LE(&srcL6V5U5[2], Pack_L6V5U5(63, 15, 0));
	Write_U16_LE(&srcL6V5U5[4], Pack_L6V5U5(31, -1, 15));
	std::array<std::uint8_t, 12> dstSnorm{};
	desc.sourceFormat = LegacyFormat::L6V5U5;
	desc.source = srcL6V5U5.data();
	desc.destination = dstSnorm.data();
	ASSERT_TRUE(Convert_Subresource(desc));
	EXPECT_EQ(static_cast<std::int8_t>(dstSnorm[0]), -128);
	EXPECT_EQ(static_cast<std::int8_t>(dstSnorm[1]), -128);
	EXPECT_EQ(static_cast<std::int8_t>(dstSnorm[2]), 0);
	EXPECT_EQ(static_cast<std::int8_t>(dstSnorm[3]), 127);
	EXPECT_EQ(static_cast<std::int8_t>(dstSnorm[4]), 0);
	EXPECT_EQ(static_cast<std::int8_t>(dstSnorm[5]), 127);
	EXPECT_EQ(static_cast<std::int8_t>(dstSnorm[6]), 127);
	EXPECT_EQ(static_cast<std::int8_t>(dstSnorm[7]), 127);
	EXPECT_EQ(static_cast<std::int8_t>(dstSnorm[8]), 127);
	EXPECT_EQ(static_cast<std::int8_t>(dstSnorm[9]), -8);
	EXPECT_EQ(static_cast<std::int8_t>(dstSnorm[10]), 62);
	EXPECT_EQ(static_cast<std::int8_t>(dstSnorm[11]), 127);

	const std::array<std::uint8_t, 8> srcX8L8V8U8 = {
		static_cast<std::uint8_t>(static_cast<std::int8_t>(-64)),
		static_cast<std::uint8_t>(static_cast<std::int8_t>(64)),
		0x00, 0xAA,
		0x7F, 0x80, 0xFF, 0x55
	};
	std::array<std::uint8_t, 8> dstX8{};
	desc.sourceFormat = LegacyFormat::X8L8V8U8;
	desc.width = 2;
	desc.source = srcX8L8V8U8.data();
	desc.destination = dstX8.data();
	ASSERT_TRUE(Convert_Subresource(desc));
	EXPECT_EQ(static_cast<std::int8_t>(dstX8[0]), -64);
	EXPECT_EQ(static_cast<std::int8_t>(dstX8[1]), 64);
	EXPECT_EQ(static_cast<std::int8_t>(dstX8[2]), 0);
	EXPECT_EQ(static_cast<std::int8_t>(dstX8[3]), 127);
	EXPECT_EQ(static_cast<std::int8_t>(dstX8[4]), 127);
	EXPECT_EQ(static_cast<std::int8_t>(dstX8[5]), -128);
	EXPECT_EQ(static_cast<std::int8_t>(dstX8[6]), 127);
	EXPECT_EQ(static_cast<std::int8_t>(dstX8[7]), 127);

	const std::array<float, 2> srcFloat = {0.25f, 1.0f};
	std::array<float, 2> dstFloat{};
	desc.sourceFormat = LegacyFormat::R32Float;
	desc.source = srcFloat.data();
	desc.destination = dstFloat.data();
	ASSERT_TRUE(Convert_Subresource(desc));
	EXPECT_EQ(dstFloat, srcFloat);
}

TEST(RenderTextureConvertTest, ColorKeyEdgeValues)
{
	const std::array<std::uint8_t, 16> src = {
		0xFF, 0x00, 0xFF, 0x80,
		0xFE, 0x00, 0xFF, 0x80,
		0xFF, 0x01, 0xFF, 0x80,
		0xFF, 0x00, 0xFE, 0x80
	};
	std::array<std::uint8_t, 16> dst{};
	ConvertSubresourceDesc desc;
	desc.sourceFormat = LegacyFormat::A8R8G8B8;
	desc.width = 4;
	desc.height = 1;
	desc.source = src.data();
	desc.destination = dst.data();
	desc.options.colorKey = {true, 0xFF, 0x00, 0xFF};
	ASSERT_TRUE(Convert_Subresource(desc));
	EXPECT_EQ(dst[3], 0x00);
	EXPECT_EQ(dst[7], 0x80);
	EXPECT_EQ(dst[11], 0x80);
	EXPECT_EQ(dst[15], 0x80);

	std::array<std::uint8_t, 4> src565{};
	Write_U16_LE(&src565[0], Pack_R5G6B5(31, 0, 31));
	Write_U16_LE(&src565[2], Pack_R5G6B5(31, 1, 31));
	std::array<std::uint8_t, 8> dst565{};
	desc.sourceFormat = LegacyFormat::R5G6B5;
	desc.width = 2;
	desc.source = src565.data();
	desc.destination = dst565.data();
	ASSERT_TRUE(Convert_Subresource(desc));
	EXPECT_EQ(dst565[3], 0x00);
	EXPECT_EQ(dst565[7], 0xFF);

	const std::array<std::uint8_t, 2> srcL8 = {0x00, 0x01};
	desc.sourceFormat = LegacyFormat::L8;
	desc.source = srcL8.data();
	desc.options.colorKey = {true, 0x00, 0x00, 0x00};
	ASSERT_TRUE(Convert_Subresource(desc));
	EXPECT_EQ(dst565[3], 0x00);
	EXPECT_EQ(dst565[7], 0xFF);
}

TEST(RenderTextureConvertTest, OddSizeAndPitchPaddingPreserveSentinelBytes)
{
	constexpr std::uint32_t width = 5;
	constexpr std::uint32_t height = 3;
	constexpr std::uint32_t srcRowPitch = 19;
	constexpr std::uint32_t dstRowPitch = 28;
	std::vector<std::uint8_t> src(srcRowPitch * height, 0xEE);
	for (std::uint32_t y = 0; y < height; ++y)
	{
		for (std::uint32_t x = 0; x < width; ++x)
		{
			src[y * srcRowPitch + x * 3 + 0] = static_cast<std::uint8_t>(x + y * 10);
			src[y * srcRowPitch + x * 3 + 1] = static_cast<std::uint8_t>(x + y * 10 + 1);
			src[y * srcRowPitch + x * 3 + 2] = static_cast<std::uint8_t>(x + y * 10 + 2);
		}
	}

	constexpr std::uint8_t sentinel = 0x5A;
	std::vector<std::uint8_t> dst(dstRowPitch * height, sentinel);
	ConvertSubresourceDesc desc;
	desc.sourceFormat = LegacyFormat::R8G8B8;
	desc.width = width;
	desc.height = height;
	desc.source = src.data();
	desc.sourceRowPitch = srcRowPitch;
	desc.destination = dst.data();
	desc.destinationRowPitch = dstRowPitch;
	ASSERT_TRUE(Convert_Subresource(desc));

	for (std::uint32_t y = 0; y < height; ++y)
	{
		for (std::uint32_t x = 0; x < width; ++x)
		{
			const std::size_t off = y * dstRowPitch + x * 4;
			EXPECT_EQ(dst[off + 0], static_cast<std::uint8_t>(x + y * 10));
			EXPECT_EQ(dst[off + 1], static_cast<std::uint8_t>(x + y * 10 + 1));
			EXPECT_EQ(dst[off + 2], static_cast<std::uint8_t>(x + y * 10 + 2));
			EXPECT_EQ(dst[off + 3], 0xFF);
		}
		for (std::uint32_t pad = width * 4; pad < dstRowPitch; ++pad)
			EXPECT_EQ(dst[y * dstRowPitch + pad], sentinel);
	}
}

TEST(RenderTextureConvertTest, BlockCompressedPassThroughWithOneByOneMipAndPadding)
{
	constexpr std::uint32_t srcRowPitch = 24;
	constexpr std::uint32_t dstRowPitch = 32;
	constexpr std::uint32_t srcSlicePitch = 64;
	constexpr std::uint32_t dstSlicePitch = 80;
	std::vector<std::uint8_t> src(srcSlicePitch * 2, 0xAA);
	for (std::uint32_t z = 0; z < 2; ++z)
		for (std::uint32_t r = 0; r < 2; ++r)
			for (std::uint32_t b = 0; b < 16; ++b)
				src[z * srcSlicePitch + r * srcRowPitch + b] = static_cast<std::uint8_t>(z * 64 + r * 16 + b);

	std::vector<std::uint8_t> dst(dstSlicePitch * 2, 0xCC);
	ConvertSubresourceDesc desc;
	desc.sourceFormat = LegacyFormat::DXT1;
	desc.width = 5;
	desc.height = 5;
	desc.depth = 2;
	desc.source = src.data();
	desc.sourceRowPitch = srcRowPitch;
	desc.sourceSlicePitch = srcSlicePitch;
	desc.destination = dst.data();
	desc.destinationRowPitch = dstRowPitch;
	desc.destinationSlicePitch = dstSlicePitch;
	ASSERT_TRUE(Convert_Subresource(desc));

	for (std::uint32_t z = 0; z < 2; ++z)
	{
		for (std::uint32_t r = 0; r < 2; ++r)
		{
			for (std::uint32_t b = 0; b < 16; ++b)
				EXPECT_EQ(dst[z * dstSlicePitch + r * dstRowPitch + b], static_cast<std::uint8_t>(z * 64 + r * 16 + b));
			for (std::uint32_t pad = 16; pad < dstRowPitch; ++pad)
				EXPECT_EQ(dst[z * dstSlicePitch + r * dstRowPitch + pad], 0xCC);
		}
	}

	const std::array<std::uint8_t, 16> dxt5One = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
	std::array<std::uint8_t, 16> dstOne{};
	ConvertSubresourceDesc oneDesc;
	oneDesc.sourceFormat = LegacyFormat::DXT5;
	oneDesc.width = 1;
	oneDesc.height = 1;
	oneDesc.source = dxt5One.data();
	oneDesc.destination = dstOne.data();
	ASSERT_TRUE(Convert_Subresource(oneDesc));
	EXPECT_EQ(dstOne, dxt5One);
}

TEST(RenderTextureConvertTest, CubeAndVolumeMipChainsDownToOneByOne)
{
	std::array<std::vector<std::uint8_t>, 3> cubeSrc;
	std::array<std::vector<std::uint8_t>, 3> cubeDst;
	std::array<MipLevelData, 3> cubeLevels{};
	for (std::uint32_t level = 0; level < 3; ++level)
	{
		const std::uint32_t extent = Mip_Extent(4, level);
		cubeSrc[level].resize(static_cast<std::size_t>(extent) * extent * 6);
		for (std::uint32_t face = 0; face < 6; ++face)
		{
			const std::uint8_t val = static_cast<std::uint8_t>(level * 40 + face * 5 + 1);
			std::fill_n(cubeSrc[level].data() + static_cast<std::size_t>(face) * extent * extent,
				static_cast<std::size_t>(extent) * extent, val);
		}
		cubeDst[level].resize(static_cast<std::size_t>(extent) * extent * 6 * 4, 0);
		cubeLevels[level] = {cubeSrc[level].data(), 0, 0, cubeDst[level].data(), 0, 0};
	}

	ConvertMipChainDesc cubeDesc;
	cubeDesc.kind = TextureKind::Cube;
	cubeDesc.sourceFormat = LegacyFormat::L8;
	cubeDesc.baseWidth = 4;
	cubeDesc.baseHeight = 4;
	cubeDesc.levelCount = 3;
	cubeDesc.levels = cubeLevels.data();
	ASSERT_TRUE(Convert_Mip_Chain(cubeDesc));
	for (std::uint32_t face = 0; face < 6; ++face)
	{
		const std::uint8_t expected = static_cast<std::uint8_t>(2 * 40 + face * 5 + 1);
		EXPECT_EQ(cubeDst[2][face * 4 + 0], expected);
		EXPECT_EQ(cubeDst[2][face * 4 + 1], expected);
		EXPECT_EQ(cubeDst[2][face * 4 + 2], expected);
		EXPECT_EQ(cubeDst[2][face * 4 + 3], 0xFF);
	}

	std::array<std::vector<std::uint8_t>, 3> volSrc;
	std::array<std::vector<std::uint8_t>, 3> volDst;
	std::array<MipLevelData, 3> volLevels{};
	for (std::uint32_t level = 0; level < 3; ++level)
	{
		const std::uint32_t w = Mip_Extent(5, level);
		const std::uint32_t h = Mip_Extent(3, level);
		const std::uint32_t d = Mip_Extent(3, level);
		volSrc[level].resize(static_cast<std::size_t>(w) * h * d, static_cast<std::uint8_t>(0x30 + level));
		volDst[level].resize(static_cast<std::size_t>(w) * h * d, 0);
		volLevels[level] = {volSrc[level].data(), 0, 0, volDst[level].data(), 0, 0};
	}

	ConvertMipChainDesc volDesc;
	volDesc.kind = TextureKind::Volume;
	volDesc.sourceFormat = LegacyFormat::A8;
	volDesc.baseWidth = 5;
	volDesc.baseHeight = 3;
	volDesc.baseDepth = 3;
	volDesc.levelCount = 3;
	volDesc.levels = volLevels.data();
	ASSERT_TRUE(Convert_Mip_Chain(volDesc));
	EXPECT_EQ(volDst[0].size(), 45u);
	EXPECT_EQ(volDst[1].size(), 2u);
	EXPECT_EQ(volDst[2].size(), 1u);
	EXPECT_EQ(volDst[0][44], 0x30);
	EXPECT_EQ(volDst[1][1], 0x31);
	EXPECT_EQ(volDst[2][0], 0x32);
}

TEST(RenderTextureConvertTest, InnerSubRectanglePaddedAndBlockAligned)
{
	constexpr std::uint32_t srcW = 6;
	constexpr std::uint32_t srcH = 5;
	constexpr std::uint32_t srcPitch = srcW * 2 + 4;
	std::vector<std::uint8_t> srcSurface(srcPitch * srcH, 0x00);
	for (std::uint32_t y = 0; y < 2; ++y)
		for (std::uint32_t x = 0; x < 3; ++x)
			Write_U16_LE(&srcSurface[(1 + y) * srcPitch + (1 + x) * 2], Pack_R5G6B5(31, static_cast<std::uint8_t>(x * 20), 0));

	constexpr std::uint32_t dstW = 7;
	constexpr std::uint32_t dstH = 5;
	constexpr std::uint32_t dstPitch = dstW * 4 + 8;
	constexpr std::uint8_t sentinel = 0x77;
	std::vector<std::uint8_t> dstSurface(dstPitch * dstH, sentinel);

	ConvertSubresourceDesc sub;
	sub.sourceFormat = LegacyFormat::R5G6B5;
	sub.width = 3;
	sub.height = 2;
	sub.source = srcSurface.data() + 1 * srcPitch + 1 * 2;
	sub.sourceRowPitch = srcPitch;
	sub.destination = dstSurface.data() + 1 * dstPitch + 2 * 4;
	sub.destinationRowPitch = dstPitch;
	ASSERT_TRUE(Convert_Subresource(sub));

	for (std::uint32_t y = 0; y < dstH; ++y)
	{
		for (std::uint32_t x = 0; x < dstW; ++x)
		{
			const bool inside = (x >= 2 && x < 5 && y >= 1 && y < 3);
			const std::size_t off = y * dstPitch + x * 4;
			if (!inside)
			{
				for (std::uint32_t c = 0; c < 4; ++c)
					EXPECT_EQ(dstSurface[off + c], sentinel);
			}
			else
			{
				EXPECT_EQ(dstSurface[off + 0], 0x00);
				EXPECT_EQ(dstSurface[off + 2], 0xFF);
				EXPECT_EQ(dstSurface[off + 3], 0xFF);
			}
		}
	}

	const TextureRegion alignedBc{0, 0, 4, 4, 0, 4, 4, 1};
	ASSERT_TRUE(Is_Valid_Block_Region(alignedBc, 12, 12));
	const TextureRegion badBc{0, 0, 2, 4, 0, 4, 4, 1};
	EXPECT_FALSE(Is_Valid_Block_Region(badBc, 12, 12));

	constexpr std::uint32_t bcPitch = 3 * 16 + 16;
	std::vector<std::uint8_t> bcSrc(bcPitch * 3, 0x11);
	for (std::uint32_t i = 0; i < 16; ++i)
		bcSrc[1 * bcPitch + 1 * 16 + i] = static_cast<std::uint8_t>(0xA0 + i);
	std::vector<std::uint8_t> bcDst(bcPitch * 3, sentinel);

	ConvertSubresourceDesc bcSub;
	bcSub.sourceFormat = LegacyFormat::DXT3;
	bcSub.width = alignedBc.width;
	bcSub.height = alignedBc.height;
	bcSub.source = bcSrc.data() + (alignedBc.y / 4) * bcPitch + (alignedBc.x / 4) * 16;
	bcSub.sourceRowPitch = bcPitch;
	bcSub.destination = bcDst.data() + (alignedBc.y / 4) * bcPitch + (alignedBc.x / 4) * 16;
	bcSub.destinationRowPitch = bcPitch;
	ASSERT_TRUE(Convert_Subresource(bcSub));

	for (std::uint32_t by = 0; by < 3; ++by)
	{
		for (std::uint32_t bx = 0; bx < 3; ++bx)
		{
			const std::size_t off = by * bcPitch + bx * 16;
			if (bx == 1 && by == 1)
			{
				for (std::uint32_t i = 0; i < 16; ++i)
					EXPECT_EQ(bcDst[off + i], static_cast<std::uint8_t>(0xA0 + i));
			}
			else
			{
				for (std::uint32_t i = 0; i < 16; ++i)
					EXPECT_EQ(bcDst[off + i], sentinel);
			}
		}
	}
}

TEST(RenderTextureConvertTest, RejectsInvalidInputs)
{
	std::array<std::uint8_t, 16> buf{};
	ConvertSubresourceDesc desc;
	desc.sourceFormat = LegacyFormat::A8R8G8B8;
	desc.width = 2;
	desc.height = 2;
	desc.source = buf.data();
	desc.destination = buf.data();

	desc.sourceFormat = LegacyFormat::D24S8;
	EXPECT_FALSE(Convert_Subresource(desc));

	desc.sourceFormat = LegacyFormat::P8;
	EXPECT_FALSE(Convert_Subresource(desc));

	desc.sourceFormat = LegacyFormat::A8R8G8B8;
	desc.sourceRowPitch = 4;
	EXPECT_FALSE(Convert_Subresource(desc));

	desc.sourceRowPitch = 8;
	desc.depth = 2;
	desc.sourceSlicePitch = 8;
	EXPECT_FALSE(Convert_Subresource(desc));

	MipLevelData level{buf.data(), 0, 0, buf.data(), 0, 0};
	ConvertMipChainDesc badCube;
	badCube.kind = TextureKind::Cube;
	badCube.sourceFormat = LegacyFormat::A8;
	badCube.baseWidth = 4;
	badCube.baseHeight = 2;
	badCube.levelCount = 1;
	badCube.levels = &level;
	EXPECT_FALSE(Convert_Mip_Chain(badCube));

	ConvertMipChainDesc tooManyMips;
	tooManyMips.kind = TextureKind::Texture2D;
	tooManyMips.sourceFormat = LegacyFormat::A8;
	tooManyMips.baseWidth = 2;
	tooManyMips.baseHeight = 2;
	tooManyMips.levelCount = 3;
	tooManyMips.levels = &level;
	EXPECT_FALSE(Convert_Mip_Chain(tooManyMips));
}
}
