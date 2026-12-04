#include "RenderEffectLayouts.h"

namespace Render
{
VertexElements Effect_Elements(EffectVertexFormat format)
{
	const EffectFormatTable table = Effect_Format(format);
	VertexElements result;
	if (table.count == 0)
		return result;
	result.elements.assign(table.elements.begin(), table.elements.begin() + table.count);
	result.stride = table.stride;
	result.valid = true;
	return result;
}

bool Usage_From_D3D(std::uint32_t code, VertexUsage &usage)
{
	switch (code)
	{
	case 0: usage = VertexUsage::Position; return true;
	case 1: usage = VertexUsage::BlendWeight; return true;
	case 2: usage = VertexUsage::BlendIndices; return true;
	case 3: usage = VertexUsage::Normal; return true;
	case 4: usage = VertexUsage::PointSize; return true;
	case 5: usage = VertexUsage::TexCoord; return true;
	case 6: usage = VertexUsage::Tangent; return true;
	case 7: usage = VertexUsage::Binormal; return true;
	case 9: usage = VertexUsage::PositionTransformed; return true;
	case 10: usage = VertexUsage::Color; return true;
	default: return false;
	}
}

bool Effect_Layout(const VertexElements &elements, const std::vector<ShaderInput> &inputs, VertexLayoutDesc &layout)
{
	layout = VertexLayoutDesc{};
	for (const ShaderInput &input : inputs)
	{
		bool supplied = false;
		for (const VertexElement &element : elements.elements)
			supplied = supplied || (element.usage == input.usage && element.usageIndex == input.usageIndex);
		if (!supplied)
			return false;
	}
	const auto locationOf = [&inputs](VertexUsage usage, std::uint32_t usageIndex, std::uint32_t &location) {
		for (const ShaderInput &input : inputs)
			if (input.usage == usage && input.usageIndex == usageIndex)
			{
				location = input.location;
				return true;
			}
		return false;
	};
	return Layout_From_Elements(elements, locationOf, layout);
}

bool Layout_From_Fvf(std::uint32_t fvf, VertexLayoutDesc &layout)
{
	return Layout_From_Elements(Elements_From_Fvf(fvf), Fixed_Function_Location, layout);
}
}
