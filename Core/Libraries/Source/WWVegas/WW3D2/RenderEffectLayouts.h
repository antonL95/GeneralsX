#pragma once

#include "RenderVertexElements.h"

#include <array>
#include <cstdint>
#include <vector>

namespace Render
{
enum class EffectVertexFormat : std::uint8_t
{
	Water,
	PcaWater,
	RiverWater,
	Terrain,
	ShadowTerrain,
	Model,
	DefaultMesh,
	Vegetation,
	GpuParticle
};

constexpr std::uint32_t EffectVertexFormatCount = 9;
constexpr std::uint32_t MaxEffectElements = 5;

struct EffectFormatTable
{
	std::array<VertexElement, MaxEffectElements> elements{};
	std::uint32_t count = 0;
	std::uint32_t stride = 0;
};

constexpr VertexElement Effect_Element(std::uint32_t offset, AttributeFormat format, VertexUsage usage, std::uint32_t usageIndex = 0)
{
	VertexElement element;
	element.offset = offset;
	element.format = format;
	element.usage = usage;
	element.usageIndex = usageIndex;
	return element;
}

constexpr EffectFormatTable Effect_Format(EffectVertexFormat format)
{
	constexpr auto position = Effect_Element(0, AttributeFormat::Float3, VertexUsage::Position);
	constexpr auto normal = Effect_Element(12, AttributeFormat::Float3, VertexUsage::Normal);
	switch (format)
	{
	case EffectVertexFormat::Water:
		return {{position, normal}, 2, 40};
	case EffectVertexFormat::PcaWater:
		return {{position, normal, Effect_Element(24, AttributeFormat::Float2, VertexUsage::TexCoord, 0),
			Effect_Element(32, AttributeFormat::Float2, VertexUsage::TexCoord, 1)}, 4, 40};
	case EffectVertexFormat::RiverWater:
		return {{position, Effect_Element(12, AttributeFormat::ColorBGRA8, VertexUsage::Color, 0),
			Effect_Element(16, AttributeFormat::Float2, VertexUsage::TexCoord, 0),
			Effect_Element(24, AttributeFormat::Float2, VertexUsage::TexCoord, 1)}, 4, 32};
	case EffectVertexFormat::Terrain:
		return {{position, normal, Effect_Element(24, AttributeFormat::ColorBGRA8, VertexUsage::Color, 0),
			Effect_Element(28, AttributeFormat::Float2, VertexUsage::TexCoord, 0)}, 4, 40};
	case EffectVertexFormat::ShadowTerrain:
		return {{position, normal, Effect_Element(36, AttributeFormat::ColorBGRA8, VertexUsage::Color, 0),
			Effect_Element(28, AttributeFormat::Float2, VertexUsage::TexCoord, 0)}, 4, 40};
	case EffectVertexFormat::Model:
		return {{position, normal, Effect_Element(24, AttributeFormat::Float3, VertexUsage::Tangent),
			Effect_Element(36, AttributeFormat::Float3, VertexUsage::Binormal),
			Effect_Element(48, AttributeFormat::Float2, VertexUsage::TexCoord, 0)}, 5, 68};
	case EffectVertexFormat::DefaultMesh:
		return {{position, normal, Effect_Element(48, AttributeFormat::Float2, VertexUsage::TexCoord, 0),
			Effect_Element(56, AttributeFormat::Float2, VertexUsage::TexCoord, 1),
			Effect_Element(64, AttributeFormat::ColorBGRA8, VertexUsage::Color, 0)}, 5, 68};
	case EffectVertexFormat::Vegetation:
		return {{position, normal, Effect_Element(24, AttributeFormat::Float2, VertexUsage::TexCoord, 0),
			Effect_Element(32, AttributeFormat::Float2, VertexUsage::TexCoord, 1),
			Effect_Element(40, AttributeFormat::ColorBGRA8, VertexUsage::Color, 0)}, 5, 44};
	case EffectVertexFormat::GpuParticle:
		return {{Effect_Element(0, AttributeFormat::Float4, VertexUsage::Position, 0),
			Effect_Element(16, AttributeFormat::Float4, VertexUsage::TexCoord, 0),
			Effect_Element(32, AttributeFormat::Float2, VertexUsage::TexCoord, 1)}, 3, 40};
	}
	return {};
}

struct ShaderInput
{
	std::uint32_t location = 0;
	VertexUsage usage = VertexUsage::Position;
	std::uint32_t usageIndex = 0;
};

VertexElements Effect_Elements(EffectVertexFormat format);
bool Usage_From_D3D(std::uint32_t code, VertexUsage &usage);
bool Effect_Layout(const VertexElements &elements, const std::vector<ShaderInput> &inputs, VertexLayoutDesc &layout);
bool Layout_From_Fvf(std::uint32_t fvf, VertexLayoutDesc &layout);
}
