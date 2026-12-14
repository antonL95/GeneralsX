#include <gtest/gtest.h>

#include "RenderTextureSampler.h"

#include <limits>
#include <string>

namespace
{
using namespace Render;

Capabilities Make_Caps(std::uint32_t maxAnisotropy)
{
	Capabilities caps;
	caps.maxAnisotropy = maxAnisotropy;
	return caps;
}

TEST(RenderTextureSamplerTest, AnUnsetMipStateKeepsTheTopLevel)
{
	constexpr std::uint32_t unset = 0x12345678u;
	SamplerDesc desc;
	ASSERT_TRUE(Apply_D3D_Mip_State(unset, unset, unset, desc));
	EXPECT_EQ(desc.minLod, 0.0f);
	EXPECT_EQ(desc.mipLodBias, 0.0f);
	ASSERT_TRUE(Apply_D3D_Mip_State(2u, 0x3f800000u, unset, desc));
	EXPECT_EQ(desc.minLod, 2.0f);
	EXPECT_EQ(desc.mipLodBias, 1.0f);
	EXPECT_FALSE(Apply_D3D_Mip_State(0u, 0x7fc00000u, unset, desc));
}

TEST(RenderTextureSamplerTest, MapsAllTextureFilterModesAndStageZeroAnisotropy)
{
	const TextureFilterState defaultWithMips = Default_Texture_Filter_State(MIP_LEVELS_ALL);
	const TextureFilterState defaultNoMips = Default_Texture_Filter_State(MIP_LEVELS_1);
	EXPECT_EQ(defaultWithMips.mipFilter, TextureFilterClass::FILTER_TYPE_DEFAULT);
	EXPECT_EQ(defaultNoMips.mipFilter, TextureFilterClass::FILTER_TYPE_NONE);

	SamplerDesc desc;
	std::string error;

	const SamplerFilterPolicy nonePolicy =
		Make_Sampler_Filter_Policy(TextureFilterClass::TEXTURE_FILTER_NONE, 8u, Make_Caps(16));
	ASSERT_TRUE(Map_Texture_Filter(defaultWithMips, nonePolicy, 0, desc, &error));
	EXPECT_EQ(desc.minFilter, Filter::Nearest);
	EXPECT_EQ(desc.magFilter, Filter::Nearest);
	EXPECT_EQ(desc.mipFilter, MipFilter::None);
	EXPECT_EQ(desc.maxAnisotropy, 1u);
	EXPECT_EQ(Effective_Anisotropy(desc), 1u);

	const SamplerFilterPolicy pointPolicy =
		Make_Sampler_Filter_Policy(TextureFilterClass::TEXTURE_FILTER_POINT, 8u, Make_Caps(16));
	ASSERT_TRUE(Map_Texture_Filter(defaultWithMips, pointPolicy, 0, desc, &error));
	EXPECT_EQ(desc.minFilter, Filter::Nearest);
	EXPECT_EQ(desc.magFilter, Filter::Nearest);
	EXPECT_EQ(desc.mipFilter, MipFilter::Nearest);
	EXPECT_EQ(desc.maxAnisotropy, 1u);

	const SamplerFilterPolicy bilinearPolicy =
		Make_Sampler_Filter_Policy(TextureFilterClass::TEXTURE_FILTER_BILINEAR, 8u, Make_Caps(16));
	ASSERT_TRUE(Map_Texture_Filter(defaultWithMips, bilinearPolicy, 0, desc, &error));
	EXPECT_EQ(desc.minFilter, Filter::Linear);
	EXPECT_EQ(desc.magFilter, Filter::Linear);
	EXPECT_EQ(desc.mipFilter, MipFilter::Nearest);
	EXPECT_EQ(desc.maxAnisotropy, 1u);

	const SamplerFilterPolicy trilinearPolicy =
		Make_Sampler_Filter_Policy(TextureFilterClass::TEXTURE_FILTER_TRILINEAR, 8u, Make_Caps(16));
	ASSERT_TRUE(Map_Texture_Filter(defaultWithMips, trilinearPolicy, 0, desc, &error));
	EXPECT_EQ(desc.minFilter, Filter::Linear);
	EXPECT_EQ(desc.magFilter, Filter::Linear);
	EXPECT_EQ(desc.mipFilter, MipFilter::Linear);
	EXPECT_EQ(desc.maxAnisotropy, 1u);

	ASSERT_TRUE(Map_Texture_Filter(defaultNoMips, trilinearPolicy, 0, desc, &error));
	EXPECT_EQ(desc.minFilter, Filter::Linear);
	EXPECT_EQ(desc.magFilter, Filter::Linear);
	EXPECT_EQ(desc.mipFilter, MipFilter::None);

	const SamplerFilterPolicy anisoPolicy = Make_Sampler_Filter_Policy(
		TextureFilterClass::TEXTURE_FILTER_ANISOTROPIC, TextureFilterClass::TEXTURE_FILTER_ANISOTROPIC_16X, Make_Caps(8));
	ASSERT_TRUE(Map_Texture_Filter(defaultWithMips, anisoPolicy, 0, desc, &error));
	EXPECT_EQ(desc.minFilter, Filter::Anisotropic);
	EXPECT_EQ(desc.magFilter, Filter::Anisotropic);
	EXPECT_EQ(desc.mipFilter, MipFilter::Linear);
	EXPECT_EQ(desc.maxAnisotropy, 8u);
	EXPECT_EQ(Effective_Anisotropy(desc), 8u);

	ASSERT_TRUE(Map_Texture_Filter(defaultWithMips, anisoPolicy, 1, desc, &error));
	EXPECT_EQ(desc.minFilter, Filter::Linear);
	EXPECT_EQ(desc.magFilter, Filter::Linear);
	EXPECT_EQ(desc.mipFilter, MipFilter::Linear);
	EXPECT_EQ(desc.maxAnisotropy, 1u);
	EXPECT_EQ(Effective_Anisotropy(desc), 1u);

	SamplerFilterPolicy allStagesAniso = anisoPolicy;
	allStagesAniso.anisotropicOnAllStages = true;
	ASSERT_TRUE(Map_Texture_Filter(defaultWithMips, allStagesAniso, 2, desc, &error));
	EXPECT_EQ(desc.minFilter, Filter::Anisotropic);
	EXPECT_EQ(desc.maxAnisotropy, 8u);
}

TEST(RenderTextureSamplerTest, AnisotropyFallbackAndFastOrNoneOverrides)
{
	const TextureFilterState defaultState = Default_Texture_Filter_State(MIP_LEVELS_ALL);
	SamplerDesc desc;

	const SamplerFilterPolicy noAnisoCap =
		Make_Sampler_Filter_Policy(TextureFilterClass::TEXTURE_FILTER_ANISOTROPIC, 8u, Make_Caps(1));
	ASSERT_TRUE(Map_Texture_Filter(defaultState, noAnisoCap, 0, desc));
	EXPECT_EQ(desc.minFilter, Filter::Linear);
	EXPECT_EQ(desc.magFilter, Filter::Linear);
	EXPECT_EQ(desc.mipFilter, MipFilter::Linear);
	EXPECT_EQ(desc.maxAnisotropy, 1u);

	const SamplerFilterPolicy anisoCap =
		Make_Sampler_Filter_Policy(TextureFilterClass::TEXTURE_FILTER_ANISOTROPIC, 4u, Make_Caps(16));
	TextureFilterState fastState = defaultState;
	fastState.minFilter = TextureFilterClass::FILTER_TYPE_FAST;
	fastState.magFilter = TextureFilterClass::FILTER_TYPE_FAST;
	fastState.mipFilter = TextureFilterClass::FILTER_TYPE_FAST;
	ASSERT_TRUE(Map_Texture_Filter(fastState, anisoCap, 0, desc));
	EXPECT_EQ(desc.minFilter, Filter::Linear);
	EXPECT_EQ(desc.magFilter, Filter::Linear);
	EXPECT_EQ(desc.mipFilter, MipFilter::Nearest);
	EXPECT_EQ(desc.maxAnisotropy, 1u);

	TextureFilterState mixedState = defaultState;
	mixedState.minFilter = TextureFilterClass::FILTER_TYPE_BEST;
	mixedState.magFilter = TextureFilterClass::FILTER_TYPE_NONE;
	mixedState.mipFilter = TextureFilterClass::FILTER_TYPE_NONE;
	ASSERT_TRUE(Map_Texture_Filter(mixedState, anisoCap, 0, desc));
	EXPECT_EQ(desc.minFilter, Filter::Anisotropic);
	EXPECT_EQ(desc.magFilter, Filter::Nearest);
	EXPECT_EQ(desc.mipFilter, MipFilter::None);
	EXPECT_EQ(desc.maxAnisotropy, 4u);
	EXPECT_EQ(Effective_Anisotropy(desc), 4u);

	SamplerFilterPolicy customDefault = anisoCap;
	customDefault.defaultMinFilter = TextureFilterClass::FILTER_TYPE_FAST;
	customDefault.defaultMagFilter = TextureFilterClass::FILTER_TYPE_NONE;
	customDefault.defaultMipFilter = TextureFilterClass::FILTER_TYPE_NONE;
	ASSERT_TRUE(Map_Texture_Filter(defaultState, customDefault, 0, desc));
	EXPECT_EQ(desc.minFilter, Filter::Linear);
	EXPECT_EQ(desc.magFilter, Filter::Nearest);
	EXPECT_EQ(desc.mipFilter, MipFilter::None);
	EXPECT_EQ(desc.maxAnisotropy, 1u);
}

TEST(RenderTextureSamplerTest, AddressModesLodBoundsAndNormalization)
{
	TextureFilterState state = Default_Texture_Filter_State(MIP_LEVELS_4);
	state.addressU = TextureFilterClass::TEXTURE_ADDRESS_CLAMP;
	state.addressV = TextureFilterClass::TEXTURE_ADDRESS_REPEAT;
	state.addressW = AddressMode::Border;
	state.mipLodBias = -0.5f;
	state.minLod = 2.0f;
	state.maxLod = 1.0f;
	state.border = BorderColor::OpaqueWhite;

	const SamplerFilterPolicy policy =
		Make_Sampler_Filter_Policy(TextureFilterClass::TEXTURE_FILTER_TRILINEAR, 16u, Make_Caps(16));
	SamplerDesc desc;
	ASSERT_TRUE(Map_Texture_Filter(state, policy, 0, desc));
	EXPECT_EQ(desc.addressU, AddressMode::Clamp);
	EXPECT_EQ(desc.addressV, AddressMode::Wrap);
	EXPECT_EQ(desc.addressW, AddressMode::Border);
	EXPECT_FLOAT_EQ(desc.mipLodBias, -0.5f);
	EXPECT_FLOAT_EQ(desc.minLod, 2.0f);
	EXPECT_FLOAT_EQ(desc.maxLod, 2.0f);
	EXPECT_EQ(desc.border, BorderColor::OpaqueWhite);

	SamplerDesc linearWithHighAniso;
	linearWithHighAniso.minFilter = Filter::Linear;
	linearWithHighAniso.magFilter = Filter::Linear;
	linearWithHighAniso.maxAnisotropy = 16;
	const SamplerDesc normalizedLinear = Normalize_Sampler_Desc(linearWithHighAniso, 16);
	EXPECT_EQ(normalizedLinear.maxAnisotropy, 1u);
	EXPECT_TRUE(Sampler_Desc_Equal(linearWithHighAniso, normalizedLinear));

	SamplerDesc anisoWithOneX;
	anisoWithOneX.minFilter = Filter::Anisotropic;
	anisoWithOneX.magFilter = Filter::Anisotropic;
	anisoWithOneX.maxAnisotropy = 1;
	const SamplerDesc normalizedOneX = Normalize_Sampler_Desc(anisoWithOneX, 16);
	EXPECT_EQ(normalizedOneX.minFilter, Filter::Linear);
	EXPECT_EQ(normalizedOneX.magFilter, Filter::Linear);
	EXPECT_EQ(normalizedOneX.maxAnisotropy, 1u);

	SamplerDesc nonFinite;
	nonFinite.mipLodBias = std::numeric_limits<float>::quiet_NaN();
	nonFinite.minLod = std::numeric_limits<float>::infinity();
	nonFinite.maxLod = -std::numeric_limits<float>::infinity();
	const SamplerDesc cleaned = Normalize_Sampler_Desc(nonFinite, 4);
	EXPECT_FLOAT_EQ(cleaned.mipLodBias, 0.0f);
	EXPECT_FLOAT_EQ(cleaned.minLod, 0.0f);
	EXPECT_FLOAT_EQ(cleaned.maxLod, 1000.0f);
}

TEST(RenderTextureSamplerTest, MapsD3DModesAndRejectsInvalidEnums)
{
	AddressMode addr = AddressMode::Wrap;
	ASSERT_TRUE(Map_D3D_Address_Mode(1, addr));
	EXPECT_EQ(addr, AddressMode::Wrap);
	ASSERT_TRUE(Map_D3D_Address_Mode(2, addr));
	EXPECT_EQ(addr, AddressMode::Mirror);
	ASSERT_TRUE(Map_D3D_Address_Mode(3, addr));
	EXPECT_EQ(addr, AddressMode::Clamp);
	ASSERT_TRUE(Map_D3D_Address_Mode(4, addr));
	EXPECT_EQ(addr, AddressMode::Border);
	ASSERT_TRUE(Map_D3D_Address_Mode(5, addr));
	EXPECT_EQ(addr, AddressMode::MirrorOnce);
	std::string err;
	EXPECT_FALSE(Map_D3D_Address_Mode(0, addr, &err));
	EXPECT_FALSE(err.empty());
	EXPECT_FALSE(Map_D3D_Address_Mode(6, addr, &err));

	Filter filter = Filter::Nearest;
	ASSERT_TRUE(Map_D3D_Filter_Mode(1, filter));
	EXPECT_EQ(filter, Filter::Nearest);
	ASSERT_TRUE(Map_D3D_Filter_Mode(2, filter));
	EXPECT_EQ(filter, Filter::Linear);
	ASSERT_TRUE(Map_D3D_Filter_Mode(3, filter));
	EXPECT_EQ(filter, Filter::Anisotropic);
	EXPECT_FALSE(Map_D3D_Filter_Mode(0, filter, &err));
	EXPECT_FALSE(Map_D3D_Filter_Mode(4, filter, &err));

	MipFilter mip = MipFilter::None;
	ASSERT_TRUE(Map_D3D_Mip_Filter_Mode(0, mip));
	EXPECT_EQ(mip, MipFilter::None);
	ASSERT_TRUE(Map_D3D_Mip_Filter_Mode(1, mip));
	EXPECT_EQ(mip, MipFilter::Nearest);
	ASSERT_TRUE(Map_D3D_Mip_Filter_Mode(2, mip));
	EXPECT_EQ(mip, MipFilter::Linear);
	EXPECT_FALSE(Map_D3D_Mip_Filter_Mode(3, mip, &err));

	SamplerDesc out;
	TextureFilterState badState = Default_Texture_Filter_State(MIP_LEVELS_1);
	badState.minFilter = TextureFilterClass::FILTER_TYPE_COUNT;
	const SamplerFilterPolicy validPolicy =
		Make_Sampler_Filter_Policy(TextureFilterClass::TEXTURE_FILTER_BILINEAR, 1u, Make_Caps(4));
	EXPECT_FALSE(Map_Texture_Filter(badState, validPolicy, 0, out, &err));

	badState = Default_Texture_Filter_State(MIP_LEVELS_1);
	badState.addressU = static_cast<TextureFilterClass::TxtAddrMode>(99);
	EXPECT_FALSE(Map_Texture_Filter(badState, validPolicy, 0, out, &err));

	SamplerFilterPolicy badPolicy = validPolicy;
	badPolicy.filterMode = TextureFilterClass::TEXTURE_FILTER_COUNT;
	EXPECT_FALSE(Map_Texture_Filter(Default_Texture_Filter_State(MIP_LEVELS_1), badPolicy, 0, out, &err));
}
}
