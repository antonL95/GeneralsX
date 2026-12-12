#include "RetailShader/Msl.h"
#include "RetailShader/Translator.h"

namespace RetailShader
{

uint32_t textureSlotMask(const Interface &shaderInterface)
{
	uint32_t mask = 0;
	for (const auto &texture : shaderInterface.textures)
		if (texture.vertexStage == !shaderInterface.pixel && texture.slot < 32)
			mask |= 1u << texture.slot;
	return mask;
}

MslOptions mslContract(bool pixel, uint32_t textureSlotMask)
{
	MslOptions options;
	options.pixel = pixel;
	options.resources.push_back(
		{0, pixel ? glslPixelConstantBinding : glslVertexConstantBinding, pixel ? mslPixelConstantBuffer : mslVertexConstantBuffer, false});
	options.resources.push_back({0, pixel ? glslPixelInstanceBinding : glslVertexInstanceBinding,
		pixel ? mslPixelInstanceBuffer : mslVertexInstanceBuffer, false});
	const uint32_t storageBase = pixel ? glslPixelStorageBinding : glslVertexStorageBinding;
	for (uint32_t slot = 0; slot < glslStorageSlotCount; ++slot)
		options.resources.push_back({0, storageBase + slot, mslStorageBuffer + slot, false});
	const uint32_t base = pixel ? glslPixelTextureBinding : glslVertexTextureBinding;
	for (uint32_t slot = 0; slot < textureSlotCount; ++slot)
		if (textureSlotMask & (1u << slot))
			options.resources.push_back({0, base + slot, slot, false});
	return options;
}

}
