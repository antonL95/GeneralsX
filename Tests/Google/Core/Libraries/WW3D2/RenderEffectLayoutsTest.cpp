#include <gtest/gtest.h>

#include "RenderEffectLayouts.h"

#include <cstdint>
#include <iterator>
#include <set>
#include <vector>

namespace
{
using namespace Render;

constexpr EffectVertexFormat AllFormats[] = {EffectVertexFormat::Water, EffectVertexFormat::PcaWater,
	EffectVertexFormat::RiverWater, EffectVertexFormat::Terrain, EffectVertexFormat::ShadowTerrain, EffectVertexFormat::Model,
	EffectVertexFormat::DefaultMesh, EffectVertexFormat::Vegetation, EffectVertexFormat::GpuParticle};

std::vector<ShaderInput> Reading_Every_Element(const VertexElements &elements)
{
	std::vector<ShaderInput> inputs;
	std::uint32_t reg = 0;
	for (const VertexElement &element : elements.elements)
		inputs.push_back({reg++, element.usage, element.usageIndex});
	return inputs;
}

TEST(RenderEffectLayouts, EveryFormatFitsItsStrideWithoutOverlap)
{
	static_assert(std::size(AllFormats) == EffectVertexFormatCount);
	for (const EffectVertexFormat format : AllFormats)
	{
		const VertexElements elements = Effect_Elements(format);
		ASSERT_TRUE(elements.valid) << int(format);
		ASSERT_GE(elements.elements.size(), 2u);
		EXPECT_EQ(elements.elements[0].usage, VertexUsage::Position);
		EXPECT_EQ(elements.elements[0].offset, 0u);
		std::set<std::uint32_t> bytes;
		for (const VertexElement &element : elements.elements)
		{
			EXPECT_EQ(element.stream, 0u);
			EXPECT_LE(element.offset + Attribute_Bytes(element.format), elements.stride) << int(format);
			for (std::uint32_t byte = 0; byte < Attribute_Bytes(element.format); ++byte)
				EXPECT_TRUE(bytes.insert(element.offset + byte).second) << int(format) << " byte " << element.offset + byte;
		}
	}
}

TEST(RenderEffectLayouts, FormatsMatchTheEffectDeclarations)
{
	EXPECT_EQ(Effect_Elements(EffectVertexFormat::Water).stride, 40u);
	EXPECT_EQ(Effect_Elements(EffectVertexFormat::Water).elements.size(), 2u);
	EXPECT_EQ(Effect_Elements(EffectVertexFormat::RiverWater).elements[1].format, AttributeFormat::ColorBGRA8);
	EXPECT_EQ(Effect_Elements(EffectVertexFormat::Terrain).elements[2].offset, 24u);
	EXPECT_EQ(Effect_Elements(EffectVertexFormat::ShadowTerrain).elements[2].offset, 36u);
	const VertexElements model = Effect_Elements(EffectVertexFormat::Model);
	EXPECT_EQ(model.stride, 68u);
	EXPECT_EQ(model.elements[2].usage, VertexUsage::Tangent);
	EXPECT_EQ(model.elements[3].usage, VertexUsage::Binormal);
	const VertexElements mesh = Effect_Elements(EffectVertexFormat::DefaultMesh);
	EXPECT_EQ(mesh.elements[4].usage, VertexUsage::Color);
	const VertexElements gpu = Effect_Elements(EffectVertexFormat::GpuParticle);
	ASSERT_TRUE(gpu.valid);
	EXPECT_EQ(gpu.stride, 40u);
	ASSERT_EQ(gpu.elements.size(), 3u);
	EXPECT_EQ(gpu.elements[0].format, AttributeFormat::Float4);
	EXPECT_EQ(gpu.elements[0].usage, VertexUsage::Position);
	EXPECT_EQ(gpu.elements[1].offset, 16u);
	EXPECT_EQ(gpu.elements[1].format, AttributeFormat::Float4);
	EXPECT_EQ(gpu.elements[1].usage, VertexUsage::TexCoord);
	EXPECT_EQ(gpu.elements[2].offset, 32u);
	EXPECT_EQ(gpu.elements[2].format, AttributeFormat::Float2);
	EXPECT_EQ(gpu.elements[2].usageIndex, 1u);
	EXPECT_EQ(mesh.elements[4].offset, 64u);
	EXPECT_EQ(Effect_Elements(EffectVertexFormat::Vegetation).stride, 44u);
}

TEST(RenderEffectLayouts, ReadsTheTranslatorUsageCodes)
{
	const std::pair<std::uint32_t, VertexUsage> known[] = {{0, VertexUsage::Position}, {1, VertexUsage::BlendWeight},
		{2, VertexUsage::BlendIndices}, {3, VertexUsage::Normal}, {4, VertexUsage::PointSize}, {5, VertexUsage::TexCoord},
		{6, VertexUsage::Tangent}, {7, VertexUsage::Binormal}, {9, VertexUsage::PositionTransformed}, {10, VertexUsage::Color}};
	for (const auto &[code, expected] : known)
	{
		VertexUsage usage = VertexUsage::Position;
		ASSERT_TRUE(Usage_From_D3D(code, usage)) << code;
		EXPECT_EQ(usage, expected) << code;
	}
	VertexUsage usage = VertexUsage::Position;
	for (const std::uint32_t code : {8u, 11u, 12u, 13u, 255u})
		EXPECT_FALSE(Usage_From_D3D(code, usage)) << code;
}

TEST(RenderEffectLayouts, EveryFormatPlacesEachElementAtItsInputRegister)
{
	for (const EffectVertexFormat format : AllFormats)
	{
		const VertexElements elements = Effect_Elements(format);
		const std::vector<ShaderInput> inputs = Reading_Every_Element(elements);
		VertexLayoutDesc layout;
		ASSERT_TRUE(Effect_Layout(elements, inputs, layout)) << int(format);
		ASSERT_EQ(layout.attributeCount, elements.elements.size());
		EXPECT_EQ(layout.streamCount, 1u);
		EXPECT_EQ(layout.streams[0].stride, elements.stride);
		for (std::uint32_t index = 0; index < layout.attributeCount; ++index)
		{
			EXPECT_EQ(layout.attributes[index].location, index) << int(format);
			EXPECT_EQ(layout.attributes[index].offset, elements.elements[index].offset) << int(format);
			EXPECT_EQ(layout.attributes[index].format, elements.elements[index].format) << int(format);
		}
	}
}

TEST(RenderEffectLayouts, LocationsComeFromTheShaderNotTheDeclarationOrder)
{
	const VertexElements model = Effect_Elements(EffectVertexFormat::Model);
	const std::vector<ShaderInput> inputs = {{3, VertexUsage::TexCoord, 0}, {0, VertexUsage::Position, 0}, {7, VertexUsage::Tangent, 0}};
	VertexLayoutDesc layout;
	ASSERT_TRUE(Effect_Layout(model, inputs, layout));
	ASSERT_EQ(layout.attributeCount, 3u);
	EXPECT_EQ(layout.attributes[0].location, 0u);
	EXPECT_EQ(layout.attributes[0].offset, 0u);
	EXPECT_EQ(layout.attributes[1].location, 7u);
	EXPECT_EQ(layout.attributes[1].offset, 24u);
	EXPECT_EQ(layout.attributes[2].location, 3u);
	EXPECT_EQ(layout.attributes[2].offset, 48u);
}

TEST(RenderEffectLayouts, RefusesAShaderInputTheFormatLacks)
{
	const std::vector<ShaderInput> inputs = {{0, VertexUsage::Position, 0}, {1, VertexUsage::TexCoord, 0}};
	VertexLayoutDesc layout;
	EXPECT_FALSE(Effect_Layout(Effect_Elements(EffectVertexFormat::Water), inputs, layout));
	EXPECT_EQ(layout.attributeCount, 0u);
	const std::vector<ShaderInput> second = {{0, VertexUsage::Position, 0}, {1, VertexUsage::TexCoord, 2}};
	EXPECT_FALSE(Effect_Layout(Effect_Elements(EffectVertexFormat::Vegetation), second, layout));
}

TEST(RenderEffectLayouts, FvfLayoutsUseTheFixedFunctionLocations)
{
	constexpr std::uint32_t dynamicFvf = Fvf::Xyz | Fvf::Normal | Fvf::Diffuse | (2u << Fvf::TexCountShift);
	VertexLayoutDesc layout;
	ASSERT_TRUE(Layout_From_Fvf(dynamicFvf, layout));
	ASSERT_EQ(layout.attributeCount, 5u);
	const std::uint32_t locations[] = {0, 1, 2, 4, 5};
	const std::uint32_t offsets[] = {0, 12, 24, 28, 36};
	for (std::uint32_t index = 0; index < 5; ++index)
	{
		EXPECT_EQ(layout.attributes[index].location, locations[index]);
		EXPECT_EQ(layout.attributes[index].offset, offsets[index]);
	}
	EXPECT_EQ(layout.streams[0].stride, 44u);
	EXPECT_FALSE(Layout_From_Fvf(Fvf::Normal, layout));
}

TEST(RenderEffectLayouts, FvfLayoutCoversEveryMeshFvfTheRegistrationBuilds)
{
	int checked = 0;
	for (std::uint32_t extras = 0; extras < 8; ++extras)
		for (std::uint32_t uvs = 0; uvs <= 8; ++uvs)
		{
			const std::uint32_t fvf = Fvf::Xyz | ((extras & 1) ? Fvf::Normal : 0) | ((extras & 2) ? Fvf::Diffuse : 0) |
				((extras & 4) ? Fvf::Specular : 0) | (uvs << Fvf::TexCountShift);
			VertexLayoutDesc layout;
			ASSERT_TRUE(Layout_From_Fvf(fvf, layout)) << fvf;
			const VertexElements elements = Elements_From_Fvf(fvf);
			ASSERT_EQ(layout.attributeCount, elements.elements.size()) << fvf;
			std::set<std::uint32_t> locations;
			for (std::uint32_t index = 0; index < layout.attributeCount; ++index)
				EXPECT_TRUE(locations.insert(layout.attributes[index].location).second) << fvf;
			++checked;
		}
	EXPECT_EQ(checked, 72);
}
}
