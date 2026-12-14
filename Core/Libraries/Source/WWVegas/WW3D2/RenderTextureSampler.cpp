#include "RenderTextureSampler.h"

#include <algorithm>
#include <bit>
#include <cmath>

namespace Render
{
namespace
{
void Set_Error(std::string *error, const std::string &message)
{
	if (error)
		*error = message;
}

bool Is_Valid_Filter_Type(TextureFilterClass::FilterType type)
{
	switch (type)
	{
	case TextureFilterClass::FILTER_TYPE_NONE:
	case TextureFilterClass::FILTER_TYPE_FAST:
	case TextureFilterClass::FILTER_TYPE_BEST:
	case TextureFilterClass::FILTER_TYPE_DEFAULT:
		return true;
	default:
		return false;
	}
}

bool Is_Valid_Filter_Mode(TextureFilterClass::TextureFilterMode mode)
{
	switch (mode)
	{
	case TextureFilterClass::TEXTURE_FILTER_NONE:
	case TextureFilterClass::TEXTURE_FILTER_POINT:
	case TextureFilterClass::TEXTURE_FILTER_BILINEAR:
	case TextureFilterClass::TEXTURE_FILTER_TRILINEAR:
	case TextureFilterClass::TEXTURE_FILTER_ANISOTROPIC:
		return true;
	default:
		return false;
	}
}

TextureFilterClass::FilterType Resolve_Default_Type(TextureFilterClass::FilterType requested,
	TextureFilterClass::FilterType defaultReplacement)
{
	if (requested != TextureFilterClass::FILTER_TYPE_DEFAULT)
		return requested;
	if (defaultReplacement == TextureFilterClass::FILTER_TYPE_DEFAULT)
		return TextureFilterClass::FILTER_TYPE_BEST;
	return defaultReplacement;
}

Filter Resolve_Min_Mag_Filter(TextureFilterClass::FilterType resolvedType, const SamplerFilterPolicy &policy,
	std::uint32_t stage)
{
	if (resolvedType == TextureFilterClass::FILTER_TYPE_NONE)
		return Filter::Nearest;

	if (resolvedType == TextureFilterClass::FILTER_TYPE_FAST)
	{
		switch (policy.filterMode)
		{
		case TextureFilterClass::TEXTURE_FILTER_NONE:
		case TextureFilterClass::TEXTURE_FILTER_POINT:
			return Filter::Nearest;
		case TextureFilterClass::TEXTURE_FILTER_BILINEAR:
		case TextureFilterClass::TEXTURE_FILTER_TRILINEAR:
		case TextureFilterClass::TEXTURE_FILTER_ANISOTROPIC:
			return Filter::Linear;
		default:
			return Filter::Nearest;
		}
	}

	switch (policy.filterMode)
	{
	case TextureFilterClass::TEXTURE_FILTER_NONE:
	case TextureFilterClass::TEXTURE_FILTER_POINT:
		return Filter::Nearest;
	case TextureFilterClass::TEXTURE_FILTER_BILINEAR:
	case TextureFilterClass::TEXTURE_FILTER_TRILINEAR:
		return Filter::Linear;
	case TextureFilterClass::TEXTURE_FILTER_ANISOTROPIC:
	{
		const bool stageAllowsAniso = (stage == 0) || policy.anisotropicOnAllStages;
		if (stageAllowsAniso && policy.maxAnisotropy > 1 && policy.requestedAnisotropy > 1)
			return Filter::Anisotropic;
		return Filter::Linear;
	}
	default:
		return Filter::Nearest;
	}
}

MipFilter Resolve_Mip_Filter(TextureFilterClass::FilterType resolvedType, const SamplerFilterPolicy &policy)
{
	if (resolvedType == TextureFilterClass::FILTER_TYPE_NONE)
		return MipFilter::None;

	if (resolvedType == TextureFilterClass::FILTER_TYPE_FAST)
	{
		switch (policy.filterMode)
		{
		case TextureFilterClass::TEXTURE_FILTER_NONE:
			return MipFilter::None;
		case TextureFilterClass::TEXTURE_FILTER_POINT:
		case TextureFilterClass::TEXTURE_FILTER_BILINEAR:
		case TextureFilterClass::TEXTURE_FILTER_TRILINEAR:
		case TextureFilterClass::TEXTURE_FILTER_ANISOTROPIC:
			return MipFilter::Nearest;
		default:
			return MipFilter::None;
		}
	}

	switch (policy.filterMode)
	{
	case TextureFilterClass::TEXTURE_FILTER_NONE:
		return MipFilter::None;
	case TextureFilterClass::TEXTURE_FILTER_POINT:
	case TextureFilterClass::TEXTURE_FILTER_BILINEAR:
		return MipFilter::Nearest;
	case TextureFilterClass::TEXTURE_FILTER_TRILINEAR:
	case TextureFilterClass::TEXTURE_FILTER_ANISOTROPIC:
		return MipFilter::Linear;
	default:
		return MipFilter::None;
	}
}
}

SamplerFilterPolicy Make_Sampler_Filter_Policy(TextureFilterClass::TextureFilterMode filterMode,
	std::uint32_t requestedAnisotropy, const Capabilities &caps)
{
	SamplerFilterPolicy policy;
	policy.filterMode = filterMode;
	policy.maxAnisotropy = std::max<std::uint32_t>(1, caps.maxAnisotropy);
	policy.requestedAnisotropy = std::clamp<std::uint32_t>(requestedAnisotropy, 1, policy.maxAnisotropy);
	return policy;
}

SamplerFilterPolicy Make_Sampler_Filter_Policy(TextureFilterClass::TextureFilterMode filterMode,
	TextureFilterClass::AnisotropicFilterMode requestedAnisotropy, const Capabilities &caps)
{
	return Make_Sampler_Filter_Policy(filterMode, static_cast<std::uint32_t>(requestedAnisotropy), caps);
}

TextureFilterState Default_Texture_Filter_State(MipCountType mipLevelCount)
{
	TextureFilterState state;
	state.minFilter = TextureFilterClass::FILTER_TYPE_DEFAULT;
	state.magFilter = TextureFilterClass::FILTER_TYPE_DEFAULT;
	state.mipFilter = mipLevelCount != MIP_LEVELS_1 ? TextureFilterClass::FILTER_TYPE_DEFAULT
		: TextureFilterClass::FILTER_TYPE_NONE;
	state.addressU = TextureFilterClass::TEXTURE_ADDRESS_REPEAT;
	state.addressV = TextureFilterClass::TEXTURE_ADDRESS_REPEAT;
	state.addressW = AddressMode::Wrap;
	return state;
}

TextureFilterState From_Texture_Filter(const TextureFilterClass &filter, AddressMode addressW)
{
	TextureFilterState state;
	state.minFilter = filter.Get_Min_Filter();
	state.magFilter = filter.Get_Mag_Filter();
	state.mipFilter = filter.Get_Mip_Mapping();
	state.addressU = filter.Get_U_Addr_Mode();
	state.addressV = filter.Get_V_Addr_Mode();
	state.addressW = addressW;
	return state;
}

bool Map_Address_Mode(TextureFilterClass::TxtAddrMode mode, AddressMode &out, std::string *error)
{
	switch (mode)
	{
	case TextureFilterClass::TEXTURE_ADDRESS_REPEAT:
		out = AddressMode::Wrap;
		return true;
	case TextureFilterClass::TEXTURE_ADDRESS_CLAMP:
		out = AddressMode::Clamp;
		return true;
	default:
		Set_Error(error, "Unsupported TextureFilterClass::TxtAddrMode (" + std::to_string(static_cast<int>(mode)) + ")");
		return false;
	}
}

bool Map_D3D_Address_Mode(std::uint32_t rawMode, AddressMode &out, std::string *error)
{
	switch (rawMode)
	{
	case 1:
		out = AddressMode::Wrap;
		return true;
	case 2:
		out = AddressMode::Mirror;
		return true;
	case 3:
		out = AddressMode::Clamp;
		return true;
	case 4:
		out = AddressMode::Border;
		return true;
	case 5:
		out = AddressMode::MirrorOnce;
		return true;
	default:
		Set_Error(error, "Unsupported D3D address mode (" + std::to_string(rawMode) + ")");
		return false;
	}
}

bool Map_D3D_Filter_Mode(std::uint32_t rawMode, Filter &out, std::string *error)
{
	switch (rawMode)
	{
	case 1:
		out = Filter::Nearest;
		return true;
	case 2:
		out = Filter::Linear;
		return true;
	case 3:
		out = Filter::Anisotropic;
		return true;
	default:
		Set_Error(error, "Unsupported D3D filter mode (" + std::to_string(rawMode) + ")");
		return false;
	}
}

bool Map_D3D_Mip_Filter_Mode(std::uint32_t rawMode, MipFilter &out, std::string *error)
{
	switch (rawMode)
	{
	case 0:
		out = MipFilter::None;
		return true;
	case 1:
		out = MipFilter::Nearest;
		return true;
	case 2:
		out = MipFilter::Linear;
		return true;
	default:
		Set_Error(error, "Unsupported D3D mip filter mode (" + std::to_string(rawMode) + ")");
		return false;
	}
}

bool Apply_D3D_Mip_State(std::uint32_t maximumLevel, std::uint32_t lodBias, std::uint32_t unset, SamplerDesc &desc)
{
	desc.minLod = maximumLevel == unset ? 0.0f : static_cast<float>(maximumLevel);
	desc.mipLodBias = lodBias == unset ? 0.0f : std::bit_cast<float>(lodBias);
	return std::isfinite(desc.mipLodBias);
}

SamplerDesc Normalize_Sampler_Desc(const SamplerDesc &desc, std::uint32_t deviceMaxAnisotropy)
{
	SamplerDesc result = desc;
	const std::uint32_t cap = std::max<std::uint32_t>(1, deviceMaxAnisotropy);
	const bool usesAniso = result.minFilter == Filter::Anisotropic || result.magFilter == Filter::Anisotropic;
	if (!usesAniso)
	{
		result.maxAnisotropy = 1;
	}
	else
	{
		const std::uint32_t effective = std::clamp<std::uint32_t>(result.maxAnisotropy, 1, cap);
		if (effective <= 1)
		{
			if (result.minFilter == Filter::Anisotropic)
				result.minFilter = Filter::Linear;
			if (result.magFilter == Filter::Anisotropic)
				result.magFilter = Filter::Linear;
			result.maxAnisotropy = 1;
		}
		else
		{
			result.maxAnisotropy = effective;
		}
	}

	if (!std::isfinite(result.mipLodBias))
		result.mipLodBias = 0.0f;
	if (!std::isfinite(result.minLod))
		result.minLod = 0.0f;
	if (!std::isfinite(result.maxLod))
		result.maxLod = 1000.0f;
	if (result.maxLod < result.minLod)
		result.maxLod = result.minLod;

	return result;
}

bool Sampler_Desc_Equal(const SamplerDesc &a, const SamplerDesc &b)
{
	return a.addressU == b.addressU && a.addressV == b.addressV && a.addressW == b.addressW &&
		a.minFilter == b.minFilter && a.magFilter == b.magFilter && a.mipFilter == b.mipFilter &&
		Effective_Anisotropy(a) == Effective_Anisotropy(b) && a.mipLodBias == b.mipLodBias &&
		a.minLod == b.minLod && a.maxLod == b.maxLod && a.border == b.border;
}

bool Map_Texture_Filter(const TextureFilterState &state, const SamplerFilterPolicy &policy, std::uint32_t stage,
	SamplerDesc &out, std::string *error)
{
	if (!Is_Valid_Filter_Mode(policy.filterMode))
	{
		Set_Error(error, "Unsupported TextureFilterMode (" + std::to_string(static_cast<int>(policy.filterMode)) + ")");
		return false;
	}
	if (!Is_Valid_Filter_Type(state.minFilter) || !Is_Valid_Filter_Type(state.magFilter) ||
		!Is_Valid_Filter_Type(state.mipFilter))
	{
		Set_Error(error, "Unsupported TextureFilterClass::FilterType");
		return false;
	}
	if (!Is_Valid_Filter_Type(policy.defaultMinFilter) || !Is_Valid_Filter_Type(policy.defaultMagFilter) ||
		!Is_Valid_Filter_Type(policy.defaultMipFilter))
	{
		Set_Error(error, "Unsupported default FilterType in SamplerFilterPolicy");
		return false;
	}

	AddressMode addrU = AddressMode::Wrap;
	AddressMode addrV = AddressMode::Wrap;
	if (!Map_Address_Mode(state.addressU, addrU, error) || !Map_Address_Mode(state.addressV, addrV, error))
		return false;

	const auto resolvedMin = Resolve_Default_Type(state.minFilter, policy.defaultMinFilter);
	const auto resolvedMag = Resolve_Default_Type(state.magFilter, policy.defaultMagFilter);
	const auto resolvedMip = Resolve_Default_Type(state.mipFilter, policy.defaultMipFilter);

	SamplerDesc raw;
	raw.addressU = addrU;
	raw.addressV = addrV;
	raw.addressW = state.addressW;
	raw.minFilter = Resolve_Min_Mag_Filter(resolvedMin, policy, stage);
	raw.magFilter = Resolve_Min_Mag_Filter(resolvedMag, policy, stage);
	raw.mipFilter = Resolve_Mip_Filter(resolvedMip, policy);
	raw.maxAnisotropy = (raw.minFilter == Filter::Anisotropic || raw.magFilter == Filter::Anisotropic)
		? policy.requestedAnisotropy
		: 1;
	raw.mipLodBias = state.mipLodBias;
	raw.minLod = state.minLod;
	raw.maxLod = state.maxLod;
	raw.border = state.border;

	out = Normalize_Sampler_Desc(raw, policy.maxAnisotropy);
	return true;
}

bool Map_Texture_Filter(const TextureFilterClass &filter, const SamplerFilterPolicy &policy, std::uint32_t stage,
	SamplerDesc &out, std::string *error)
{
	return Map_Texture_Filter(From_Texture_Filter(filter), policy, stage, out, error);
}
}
