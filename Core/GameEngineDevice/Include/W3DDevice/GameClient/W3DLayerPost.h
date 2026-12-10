#pragma once

#include "WW3D2/RenderDevice.h"
#include "WW3D2/retailfx.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

struct W3DLayerGlowConfig
{
	int diameter = 17;
	float intensity = 1.0f;
	int textureWidth = 256;
	float radiusScale1 = 0.0f;
	float amplitude1 = 0.0f;
	float radiusScale2 = 0.0f;
	float amplitude2 = 0.0f;
};

struct W3DLayerGlowTap
{
	float offset = 0.0f;
	float weight = 0.0f;
};

std::vector<W3DLayerGlowTap> Build_Retail_Glow_Kernel(const W3DLayerGlowConfig &config);

struct W3DLayerPostSettings
{
	bool enabled = false;
	bool copy = false;
	bool bloom = false;
	bool hdr = false;
	bool fxaa = false;
	bool glow = false;
	float lookupBlend = 0.0f;
	const char *lookupName = nullptr;
	Render::TextureId lookupVolume;
};

struct W3DLayerPostCounts
{
	std::uint32_t targets = 0;
	std::uint64_t bytes = 0;
	int width = 0;
	int height = 0;
	int glowSize = 0;
};

class W3DLayerPost
{
public:
	explicit W3DLayerPost(Render::Device &device);
	~W3DLayerPost();
	W3DLayerPost(const W3DLayerPost &) = delete;
	W3DLayerPost &operator=(const W3DLayerPost &) = delete;

	using LookupEffectLoader = std::function<std::optional<RetailFX::Effect>()>;

	void Resize(int width, int height, int glowSize);
	bool Build_Pipelines(std::string *error = nullptr);
	void Set_Lookup_Effect_Loader(LookupEffectLoader loader);
	void Ensure_Lookup_Effect_Loaded();
	bool Configure_Lookup_Effect(const RetailFX::Effect &effect, std::string *error = nullptr);
	bool Has_Lookup_Effect() const { return static_cast<bool>(LookupPipeline); }
	Render::TextureId Ensure_Lookup_Volume(std::uint64_t revision, const std::uint8_t *pixels, std::uint32_t size);
	bool Ensure_Glow_Targets();
	bool Apply_Glow(Render::TextureId glowSource, Render::TextureId destination, const Render::Viewport &viewport,
		const std::vector<W3DLayerGlowTap> &taps);
	Render::TextureId Apply(Render::TextureId scene, const W3DLayerPostSettings &settings);
	bool Can_Draw_Into(Render::TextureId texture, int width, int height) const;
	W3DLayerPostCounts Counts() const;
	Render::TextureId Bloom_Target() const { return Targets[Bloom0]; }
	Render::TextureId Glow_Target() const { return Targets[Glow0]; }
	Render::TextureId Glow_Depth_Target() const { return Targets[GlowDepth]; }

	static bool Test_Flags(W3DLayerPostSettings &settings);

private:
	static const char *Test_Flag_List();
	static bool From_Old_Scene_Enabled();

	enum Target
	{
		Composite,
		Composite1,
		Bloom0,
		Bloom1,
		Glow0,
		Glow1,
		GlowDepth,
		TargetCount
	};

	enum PassShader
	{
		ShaderCopy,
		ShaderBloomExtract,
		ShaderBloomBlur4Tap,
		ShaderBloomComposite,
		ShaderBloomCompositeHdr,
		ShaderToneMapOnly,
		ShaderFxaa,
		ShaderGlowBlur4Tap,
		ShaderCount
	};

	void Ensure(Target target);
	void Ensure_Targets(const W3DLayerPostSettings &settings, bool copyOnly);
	void Release_Targets();
	void Release_Shaders();
	void Release_Lookup();
	Render::TextureId Next_Composite(Render::TextureId current) const;
	bool Draw_Lookup(Render::TextureId source, Render::TextureId volume, Render::TextureId destination, int width, int height,
		float blend);
	bool Draw_Glow_Blur(Render::TextureId source, Render::TextureId destination, bool vertical,
		const std::vector<W3DLayerGlowTap> &taps);
	bool Draw_Glow_Composite(Render::TextureId source, Render::TextureId destination, const Render::Viewport &viewport);
	bool Draw_Pass(PassShader shader, Render::TextureId destination, int width, int height, const Render::TextureId *sources,
		std::uint32_t sourceCount, const float (*tapOffsets)[2], const float (*pixelConstants)[4], std::uint32_t pixelConstantCount,
		const char *label);
	bool Draw_Quad_4Tap(PassShader shader, Render::TextureId destination, int width, int height, Render::TextureId source,
		float offsetU, float offsetV, const char *label);
	std::uint64_t Target_Bytes(Target target) const;
	int Target_Width(Target target) const;
	int Target_Height(Target target) const;

	Render::Device &Layer;
	Render::TextureId Targets[TargetCount] = {};
	Render::ShaderId VertexShader;
	Render::ShaderId PixelShaders[ShaderCount] = {};
	Render::PipelineId Pipelines[ShaderCount] = {};
	Render::PipelineId GlowBlurBlendPipeline;
	Render::PipelineId GlowCompositePipeline;
	Render::VertexLayoutId QuadLayout;
	Render::SamplerId LinearClamp;
	Render::ShaderId LookupVertexShader;
	Render::ShaderId LookupPixelShader;
	Render::PipelineId LookupPipeline;
	Render::VertexLayoutId LookupLayout;
	Render::SamplerId LookupSceneSampler;
	Render::SamplerId LookupVolumeSampler;
	Render::TextureId LookupVolumeTexture;
	std::uint64_t LookupVolumeRevision = 0;
	std::uint32_t LookupVolumeSize = 0;
	std::uint32_t VertexUniformBytes = 0;
	std::uint32_t PixelUniformBytes[ShaderCount] = {};
	std::uint32_t LookupVertexUniformBytes = 0;
	std::uint32_t LookupPixelUniformBytes = 0;
	std::uint32_t LookupPixelFixedOffset = 0;
	std::uint32_t LookupPixelFloatRegisters = 0;
	std::uint32_t LookupBlendRegister = 0;
	std::uint32_t LookupSceneSlot = 0;
	std::uint32_t LookupVolumeSlot = 1;
	Render::FixedStageUniforms LookupFixedState = {};
	LookupEffectLoader LookupLoader;
	bool LookupLoadAttempted = false;
	bool PipelinesReady = false;
	int Width = 0;
	int Height = 0;
	int GlowSize = 0;
};
