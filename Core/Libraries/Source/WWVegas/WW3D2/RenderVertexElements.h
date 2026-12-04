#pragma once

#include "RenderDevice.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace Render
{
enum class VertexUsage : std::uint8_t
{
	Position,
	PositionTransformed,
	BlendWeight,
	BlendIndices,
	Normal,
	PointSize,
	Color,
	TexCoord,
	Tangent,
	Binormal
};

struct VertexElement
{
	std::uint32_t stream = 0;
	std::uint32_t offset = 0;
	AttributeFormat format = AttributeFormat::Float3;
	VertexUsage usage = VertexUsage::Position;
	std::uint32_t usageIndex = 0;
};

struct VertexElements
{
	std::vector<VertexElement> elements;
	std::uint32_t stride = 0;
	bool valid = false;
};

namespace Fvf
{
constexpr std::uint32_t PositionMask = 0x00e;
constexpr std::uint32_t Xyz = 0x002;
constexpr std::uint32_t XyzRhw = 0x004;
constexpr std::uint32_t XyzB1 = 0x006;
constexpr std::uint32_t XyzB2 = 0x008;
constexpr std::uint32_t XyzB3 = 0x00a;
constexpr std::uint32_t XyzB4 = 0x00c;
constexpr std::uint32_t XyzB5 = 0x00e;
constexpr std::uint32_t Normal = 0x010;
constexpr std::uint32_t PointSize = 0x020;
constexpr std::uint32_t Diffuse = 0x040;
constexpr std::uint32_t Specular = 0x080;
constexpr std::uint32_t TexCountMask = 0xf00;
constexpr std::uint32_t TexCountShift = 8;
constexpr std::uint32_t LastBetaUByte4 = 0x1000;
constexpr std::uint32_t TexCoordSizeShift = 16;

constexpr std::uint32_t TexCoordSize1(std::uint32_t index) { return 3u << (index * 2 + TexCoordSizeShift); }
constexpr std::uint32_t TexCoordSize3(std::uint32_t index) { return 1u << (index * 2 + TexCoordSizeShift); }
constexpr std::uint32_t TexCoordSize4(std::uint32_t index) { return 2u << (index * 2 + TexCoordSizeShift); }
}

VertexElements Elements_From_Fvf(std::uint32_t fvf);
std::uint32_t Attribute_Bytes(AttributeFormat format);

using LocationOf = std::function<bool(VertexUsage usage, std::uint32_t usageIndex, std::uint32_t &location)>;

bool Layout_From_Elements(const VertexElements &elements, const LocationOf &locationOf, VertexLayoutDesc &layout);
bool Fixed_Function_Location(VertexUsage usage, std::uint32_t usageIndex, std::uint32_t &location);
}
