#include "RenderVertexElements.h"

namespace Render
{
namespace
{
void Add(VertexElements &result, AttributeFormat format, VertexUsage usage, std::uint32_t usageIndex)
{
	VertexElement element;
	element.offset = result.stride;
	element.format = format;
	element.usage = usage;
	element.usageIndex = usageIndex;
	result.elements.push_back(element);
	result.stride += Attribute_Bytes(format);
}

AttributeFormat Float_Format(std::uint32_t count)
{
	switch (count)
	{
	case 1: return AttributeFormat::Float1;
	case 2: return AttributeFormat::Float2;
	case 3: return AttributeFormat::Float3;
	default: return AttributeFormat::Float4;
	}
}
}

std::uint32_t Attribute_Bytes(AttributeFormat format)
{
	switch (format)
	{
	case AttributeFormat::Float1: return 4;
	case AttributeFormat::Float2: return 8;
	case AttributeFormat::Float3: return 12;
	case AttributeFormat::Float4: return 16;
	case AttributeFormat::ColorBGRA8:
	case AttributeFormat::UByte4:
	case AttributeFormat::UByte4Norm:
	case AttributeFormat::Short2:
	case AttributeFormat::Short2Norm:
	case AttributeFormat::Half2: return 4;
	case AttributeFormat::Short4:
	case AttributeFormat::Short4Norm:
	case AttributeFormat::Half4: return 8;
	}
	return 0;
}

VertexElements Elements_From_Fvf(std::uint32_t fvf)
{
	VertexElements result;
	const std::uint32_t position = fvf & Fvf::PositionMask;
	if (position == 0)
		return result;
	if (position == Fvf::XyzRhw)
		Add(result, AttributeFormat::Float4, VertexUsage::PositionTransformed, 0);
	else
		Add(result, AttributeFormat::Float3, VertexUsage::Position, 0);
	if (position >= Fvf::XyzB1 && position <= Fvf::XyzB5)
	{
		std::uint32_t betas = (position - Fvf::XyzB1) / 2 + 1;
		const bool packedIndices = (fvf & Fvf::LastBetaUByte4) != 0;
		const std::uint32_t weights = packedIndices ? betas - 1 : betas;
		if (weights > 0)
			Add(result, Float_Format(weights), VertexUsage::BlendWeight, 0);
		if (packedIndices)
			Add(result, AttributeFormat::UByte4, VertexUsage::BlendIndices, 0);
	}
	if (fvf & Fvf::Normal)
		Add(result, AttributeFormat::Float3, VertexUsage::Normal, 0);
	if (fvf & Fvf::PointSize)
		Add(result, AttributeFormat::Float1, VertexUsage::PointSize, 0);
	if (fvf & Fvf::Diffuse)
		Add(result, AttributeFormat::ColorBGRA8, VertexUsage::Color, 0);
	if (fvf & Fvf::Specular)
		Add(result, AttributeFormat::ColorBGRA8, VertexUsage::Color, 1);
	const std::uint32_t texCount = (fvf & Fvf::TexCountMask) >> Fvf::TexCountShift;
	if (texCount > 8)
		return result;
	for (std::uint32_t index = 0; index < texCount; ++index)
	{
		const std::uint32_t size = (fvf >> (index * 2 + Fvf::TexCoordSizeShift)) & 3u;
		const std::uint32_t floats = size == 0 ? 2 : size == 1 ? 3 : size == 2 ? 4 : 1;
		Add(result, Float_Format(floats), VertexUsage::TexCoord, index);
	}
	result.valid = true;
	return result;
}

bool Layout_From_Elements(const VertexElements &elements, const LocationOf &locationOf, VertexLayoutDesc &layout)
{
	layout = VertexLayoutDesc{};
	if (!elements.valid || elements.elements.size() > MaxVertexAttributes)
		return false;
	std::uint32_t streams = 0;
	for (const VertexElement &element : elements.elements)
	{
		std::uint32_t location = 0;
		if (!locationOf(element.usage, element.usageIndex, location))
			continue;
		if (element.stream >= MaxVertexStreams)
			return false;
		VertexAttribute &attribute = layout.attributes[layout.attributeCount++];
		attribute.location = location;
		attribute.stream = element.stream;
		attribute.offset = element.offset;
		attribute.format = element.format;
		if (element.stream + 1 > streams)
			streams = element.stream + 1;
	}
	layout.streamCount = streams == 0 ? 1 : streams;
	layout.streams[0].stride = elements.stride;
	return true;
}

bool Fixed_Function_Location(VertexUsage usage, std::uint32_t usageIndex, std::uint32_t &location)
{
	switch (usage)
	{
	case VertexUsage::Position:
	case VertexUsage::PositionTransformed:
		location = 0;
		return usageIndex == 0;
	case VertexUsage::Normal:
		location = 1;
		return usageIndex == 0;
	case VertexUsage::Color:
		location = 2 + usageIndex;
		return usageIndex < 2;
	case VertexUsage::TexCoord:
		location = 4 + usageIndex;
		return usageIndex < 8;
	default:
		return false;
	}
}
}
