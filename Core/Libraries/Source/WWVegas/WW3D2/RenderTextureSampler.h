#pragma once

#include "RenderDevice.h"
#include "texturefilter.h"

#include <cstdint>
#include <string>

namespace Render
{
struct SamplerFilterPolicy
{
	TextureFilterClass::TextureFilterMode filterMode = TextureFilterClass::TEXTURE_FILTER_TRILINEAR;
	std::uint32_t requestedAnisotropy = 1;
	std::uint32_t maxAnisotropy = 1;
	TextureFilterClass::FilterType defaultMinFilter = TextureFilterClass::FILTER_TYPE_BEST;
	TextureFilterClass::FilterType defaultMagFilter = TextureFilterClass::FILTER_TYPE_BEST;
	TextureFilterClass::FilterType defaultMipFilter = TextureFilterClass::FILTER_TYPE_BEST;
	bool anisotropicOnAllStages = false;
};

struct TextureFilterState
{
	TextureFilterClass::FilterType minFilter = TextureFilterClass::FILTER_TYPE_DEFAULT;
	TextureFilterClass::FilterType magFilter = TextureFilterClass::FILTER_TYPE_DEFAULT;
	TextureFilterClass::FilterType mipFilter = TextureFilterClass::FILTER_TYPE_DEFAULT;
	TextureFilterClass::TxtAddrMode addressU = TextureFilterClass::TEXTURE_ADDRESS_REPEAT;
	TextureFilterClass::TxtAddrMode addressV = TextureFilterClass::TEXTURE_ADDRESS_REPEAT;
	AddressMode addressW = AddressMode::Wrap;
	float mipLodBias = 0.0f;
	float minLod = 0.0f;
	float maxLod = 1000.0f;
	BorderColor border = BorderColor::TransparentBlack;
};

SamplerFilterPolicy Make_Sampler_Filter_Policy(TextureFilterClass::TextureFilterMode filterMode,
	std::uint32_t requestedAnisotropy, const Capabilities &caps);
SamplerFilterPolicy Make_Sampler_Filter_Policy(TextureFilterClass::TextureFilterMode filterMode,
	TextureFilterClass::AnisotropicFilterMode requestedAnisotropy, const Capabilities &caps);

TextureFilterState Default_Texture_Filter_State(MipCountType mipLevelCount = MIP_LEVELS_1);
TextureFilterState From_Texture_Filter(const TextureFilterClass &filter, AddressMode addressW = AddressMode::Wrap);

bool Map_Address_Mode(TextureFilterClass::TxtAddrMode mode, AddressMode &out, std::string *error = nullptr);
bool Map_D3D_Address_Mode(std::uint32_t rawMode, AddressMode &out, std::string *error = nullptr);
bool Map_D3D_Filter_Mode(std::uint32_t rawMode, Filter &out, std::string *error = nullptr);
bool Map_D3D_Mip_Filter_Mode(std::uint32_t rawMode, MipFilter &out, std::string *error = nullptr);

bool Apply_D3D_Mip_State(std::uint32_t maximumLevel, std::uint32_t lodBias, std::uint32_t unset, SamplerDesc &desc);

SamplerDesc Normalize_Sampler_Desc(const SamplerDesc &desc, std::uint32_t deviceMaxAnisotropy = 16);
bool Sampler_Desc_Equal(const SamplerDesc &a, const SamplerDesc &b);

bool Map_Texture_Filter(const TextureFilterState &state, const SamplerFilterPolicy &policy, std::uint32_t stage,
	SamplerDesc &out, std::string *error = nullptr);
bool Map_Texture_Filter(const TextureFilterClass &filter, const SamplerFilterPolicy &policy, std::uint32_t stage,
	SamplerDesc &out, std::string *error = nullptr);
}
