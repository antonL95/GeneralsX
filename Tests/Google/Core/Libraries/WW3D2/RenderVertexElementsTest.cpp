#include <gtest/gtest.h>

#include "RenderVertexElements.h"

#include <cstdint>

namespace
{
using namespace Render;

constexpr std::uint32_t Tex(std::uint32_t count) { return count << Fvf::TexCountShift; }

bool Sequential(VertexUsage usage, std::uint32_t usageIndex, std::uint32_t &location)
{
	switch (usage)
	{
	case VertexUsage::Position:
	case VertexUsage::PositionTransformed: location = 0; return true;
	case VertexUsage::Normal: location = 1; return true;
	case VertexUsage::Color: location = 2 + usageIndex; return true;
	case VertexUsage::TexCoord: location = 4 + usageIndex; return true;
	default: return false;
	}
}

TEST(RenderVertexElements, CoversEveryMeshFvfTheRegistrationBuilds)
{
	int checked = 0;
	for (std::uint32_t diffuse = 0; diffuse < 2; ++diffuse)
		for (std::uint32_t specular = 0; specular < 2; ++specular)
			for (std::uint32_t normal = 0; normal < 2; ++normal)
				for (std::uint32_t uvs = 0; uvs <= 8; ++uvs)
				{
					const std::uint32_t fvf = Fvf::Xyz | (diffuse ? Fvf::Diffuse : 0) | (specular ? Fvf::Specular : 0) |
						(normal ? Fvf::Normal : 0) | Tex(uvs);
					const VertexElements elements = Elements_From_Fvf(fvf);
					ASSERT_TRUE(elements.valid) << fvf;
					EXPECT_EQ(elements.stride, 12 + 12 * normal + 4 * diffuse + 4 * specular + 8 * uvs) << fvf;
					ASSERT_EQ(elements.elements.size(), 1 + normal + diffuse + specular + uvs) << fvf;

					std::uint32_t offset = 0;
					for (const VertexElement &element : elements.elements)
					{
						EXPECT_EQ(element.offset, offset) << fvf;
						EXPECT_EQ(element.stream, 0u);
						offset += Attribute_Bytes(element.format);
					}

					VertexLayoutDesc layout;
					ASSERT_TRUE(Layout_From_Elements(elements, Sequential, layout)) << fvf;
					EXPECT_EQ(layout.attributeCount, elements.elements.size());
					EXPECT_EQ(layout.streamCount, 1u);
					EXPECT_EQ(layout.streams[0].stride, elements.stride);
					++checked;
				}
	EXPECT_EQ(checked, 72);
}

TEST(RenderVertexElements, KeepsTheD3DElementOrder)
{
	const VertexElements elements =
		Elements_From_Fvf(Fvf::Xyz | Fvf::Normal | Fvf::Diffuse | Fvf::Specular | Tex(2));
	ASSERT_EQ(elements.elements.size(), 6u);
	EXPECT_EQ(elements.elements[0].usage, VertexUsage::Position);
	EXPECT_EQ(elements.elements[1].usage, VertexUsage::Normal);
	EXPECT_EQ(elements.elements[1].offset, 12u);
	EXPECT_EQ(elements.elements[2].usage, VertexUsage::Color);
	EXPECT_EQ(elements.elements[2].usageIndex, 0u);
	EXPECT_EQ(elements.elements[2].format, AttributeFormat::ColorBGRA8);
	EXPECT_EQ(elements.elements[2].offset, 24u);
	EXPECT_EQ(elements.elements[3].usageIndex, 1u);
	EXPECT_EQ(elements.elements[3].offset, 28u);
	EXPECT_EQ(elements.elements[4].usage, VertexUsage::TexCoord);
	EXPECT_EQ(elements.elements[4].offset, 32u);
	EXPECT_EQ(elements.elements[5].usageIndex, 1u);
	EXPECT_EQ(elements.elements[5].offset, 40u);
	EXPECT_EQ(elements.stride, 48u);
}

TEST(RenderVertexElements, TheDynamicFormatIs44Bytes)
{
	EXPECT_EQ(Elements_From_Fvf(Fvf::Xyz | Fvf::Normal | Fvf::Diffuse | Tex(2)).stride, 44u);
}

TEST(RenderVertexElements, ReadsTexCoordSizes)
{
	const std::uint32_t tangentFrame = Fvf::Xyz | Fvf::Normal | Fvf::Diffuse | Tex(4) | Fvf::TexCoordSize3(1) |
		Fvf::TexCoordSize3(2) | Fvf::TexCoordSize3(3);
	const VertexElements frame = Elements_From_Fvf(tangentFrame);
	ASSERT_TRUE(frame.valid);
	EXPECT_EQ(frame.elements[3].format, AttributeFormat::Float2);
	EXPECT_EQ(frame.elements[4].format, AttributeFormat::Float3);
	EXPECT_EQ(frame.elements[6].format, AttributeFormat::Float3);
	EXPECT_EQ(frame.stride, 12u + 12 + 4 + 8 + 36);

	const VertexElements displacement =
		Elements_From_Fvf(Fvf::Xyz | Fvf::Normal | Tex(3) | Fvf::TexCoordSize1(0) | Fvf::TexCoordSize4(1));
	ASSERT_TRUE(displacement.valid);
	EXPECT_EQ(displacement.elements[2].format, AttributeFormat::Float1);
	EXPECT_EQ(displacement.elements[3].format, AttributeFormat::Float4);
	EXPECT_EQ(displacement.elements[4].format, AttributeFormat::Float2);
	EXPECT_EQ(displacement.stride, 12u + 12 + 4 + 16 + 8);
}

TEST(RenderVertexElements, ScreenSpacePositionIsFourFloats)
{
	const VertexElements elements = Elements_From_Fvf(Fvf::XyzRhw | Fvf::Diffuse | Tex(1));
	ASSERT_TRUE(elements.valid);
	EXPECT_EQ(elements.elements[0].usage, VertexUsage::PositionTransformed);
	EXPECT_EQ(elements.elements[0].format, AttributeFormat::Float4);
	EXPECT_EQ(elements.stride, 28u);
}

TEST(RenderVertexElements, BlendWeightsAndPackedIndices)
{
	const VertexElements twoWeights = Elements_From_Fvf(Fvf::XyzB2 | Fvf::Normal);
	ASSERT_TRUE(twoWeights.valid);
	EXPECT_EQ(twoWeights.elements[1].usage, VertexUsage::BlendWeight);
	EXPECT_EQ(twoWeights.elements[1].format, AttributeFormat::Float2);
	EXPECT_EQ(twoWeights.stride, 12u + 8 + 12);

	const VertexElements packed = Elements_From_Fvf(Fvf::XyzB2 | Fvf::LastBetaUByte4);
	ASSERT_EQ(packed.elements.size(), 3u);
	EXPECT_EQ(packed.elements[1].format, AttributeFormat::Float1);
	EXPECT_EQ(packed.elements[2].usage, VertexUsage::BlendIndices);
	EXPECT_EQ(packed.elements[2].format, AttributeFormat::UByte4);
	EXPECT_EQ(packed.stride, 20u);
}

TEST(RenderVertexElements, RefusesWithoutPosition)
{
	EXPECT_FALSE(Elements_From_Fvf(Fvf::Normal | Tex(1)).valid);
	VertexLayoutDesc layout;
	EXPECT_FALSE(Layout_From_Elements(Elements_From_Fvf(0), Sequential, layout));
}

TEST(RenderVertexElements, LeavesOutElementsWithoutALocation)
{
	const VertexElements elements = Elements_From_Fvf(Fvf::Xyz | Fvf::Normal | Tex(1));
	VertexLayoutDesc layout;
	ASSERT_TRUE(Layout_From_Elements(elements,
		[](VertexUsage usage, std::uint32_t, std::uint32_t &location)
		{
			location = 3;
			return usage == VertexUsage::TexCoord;
		},
		layout));
	ASSERT_EQ(layout.attributeCount, 1u);
	EXPECT_EQ(layout.attributes[0].location, 3u);
	EXPECT_EQ(layout.attributes[0].offset, 24u);
	EXPECT_EQ(layout.streams[0].stride, 32u);
}

TEST(RenderVertexElements, FixedFunctionLocationsFollowTheShaderInputs)
{
	const VertexElements elements =
		Elements_From_Fvf(Fvf::Xyz | Fvf::Normal | Fvf::Diffuse | Fvf::Specular | Tex(8));
	VertexLayoutDesc layout;
	ASSERT_TRUE(Layout_From_Elements(elements, Fixed_Function_Location, layout));
	ASSERT_EQ(layout.attributeCount, 12u);
	const std::uint32_t expected[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
	for (std::uint32_t index = 0; index < 12; ++index)
	{
		EXPECT_EQ(layout.attributes[index].location, expected[index]) << index;
		EXPECT_EQ(layout.attributes[index].offset, elements.elements[index].offset) << index;
	}
	EXPECT_EQ(layout.attributes[2].format, AttributeFormat::ColorBGRA8);
	EXPECT_EQ(layout.attributes[3].format, AttributeFormat::ColorBGRA8);
}

TEST(RenderVertexElements, FixedFunctionLeavesOutBlendWeights)
{
	const VertexElements elements = Elements_From_Fvf(Fvf::XyzB2 | Fvf::Normal | Tex(1));
	VertexLayoutDesc layout;
	ASSERT_TRUE(Layout_From_Elements(elements, Fixed_Function_Location, layout));
	ASSERT_EQ(layout.attributeCount, 3u);
	EXPECT_EQ(layout.attributes[0].location, 0u);
	EXPECT_EQ(layout.attributes[1].location, 1u);
	EXPECT_EQ(layout.attributes[1].offset, 20u);
	EXPECT_EQ(layout.attributes[2].location, 4u);
	EXPECT_EQ(layout.streams[0].stride, 40u);
}

TEST(RenderVertexElements, ScreenPositionsShareLocationZero)
{
	std::uint32_t location = 99;
	EXPECT_TRUE(Fixed_Function_Location(VertexUsage::PositionTransformed, 0, location));
	EXPECT_EQ(location, 0u);
	EXPECT_FALSE(Fixed_Function_Location(VertexUsage::TexCoord, 8, location));
	EXPECT_FALSE(Fixed_Function_Location(VertexUsage::Color, 2, location));
}
}
