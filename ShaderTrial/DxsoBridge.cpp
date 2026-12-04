#include "DxsoBridge.h"

#include "dxso/dxso_module.h"
#include "dxso/dxso_reader.h"
#include "dxso/dxso_util.h"

#include <exception>

namespace ShaderTrial
{
namespace
{

dxvk::D3D9ConstantLayout layoutFor(bool pixel)
{
	dxvk::D3D9ConstantLayout layout{};
	layout.floatCount = pixel ? dxvk::caps::MaxFloatConstantsPS : dxvk::caps::MaxFloatConstantsVS;
	layout.intCount = dxvk::caps::MaxOtherConstants;
	layout.boolCount = dxvk::caps::MaxOtherConstants;
	layout.bitmaskCount = 1;
	return layout;
}

}

std::optional<DxsoResult> compileDxso(const std::vector<uint32_t> &tokens, bool pixel, std::string &error)
{
	try
	{
		dxvk::DxsoReader reader(reinterpret_cast<const char *>(tokens.data()));
		dxvk::DxsoModule module(reader);
		if ((module.info().type() == dxvk::DxsoProgramType::PixelShader) != pixel)
		{
			error = "shader stage mismatch";
			return std::nullopt;
		}
		const auto analysis = module.analyze();
		dxvk::DxsoModuleInfo info;
		info.options.strictConstantCopies = false;
		info.options.d3d9FloatEmulation = dxvk::D3D9FloatEmulation::Enabled;
		info.options.strictPow = true;
		info.options.invariantPosition = true;
		info.options.forceSamplerTypeSpecConstants = false;
		info.options.forceSampleRateShading = false;
		info.options.vertexFloatConstantBufferAsSSBO = false;
		info.options.robustness2Supported = false;
		info.options.drefScaling = 0;
		const auto shader = module.compile(info, pixel ? "trial-ps" : "trial-vs", analysis, layoutFor(pixel));
		const auto code = shader->getRawCode();
		DxsoResult result;
		result.spirv.assign(code.data(), code.data() + code.dwords());
		const auto &created = shader->info();
		result.pushConstantStages = created.pushConstStages;
		result.pushConstantSize = created.pushConstSize;
		result.inputMask = created.inputMask;
		result.outputMask = created.outputMask;
		return result;
	}
	catch (const std::exception &failure)
	{
		error = failure.what();
		return std::nullopt;
	}
}

uint32_t dxsoConstantSlot(bool pixel)
{
	return dxvk::computeResourceSlotId(pixel ? dxvk::DxsoProgramType::PixelShader : dxvk::DxsoProgramType::VertexShader,
		dxvk::DxsoBindingType::ConstantBuffer, pixel ? dxvk::DxsoConstantBuffers::PSConstantBuffer :
		dxvk::DxsoConstantBuffers::VSConstantBuffer);
}

uint32_t dxsoImageSlot(bool pixel, uint32_t sampler)
{
	return dxvk::computeResourceSlotId(pixel ? dxvk::DxsoProgramType::PixelShader : dxvk::DxsoProgramType::VertexShader,
		dxvk::DxsoBindingType::Image, sampler);
}

uint32_t dxsoFloatOffset(bool pixel)
{
	return layoutFor(pixel).floatOffset();
}

uint32_t dxsoLinkerSlot(uint32_t usage, uint32_t index)
{
	return dxvk::RegisterLinkerSlot(dxvk::DxsoSemantic{static_cast<dxvk::DxsoUsage>(usage), index});
}

}
