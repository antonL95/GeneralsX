#pragma once

#include "WW3D2/RenderDevice.h"

#include <cstdint>
#include <string>

struct W3DLayerPostSettings
{
	bool enabled = false;
	bool copy = false;
	bool bloom = false;
	bool hdr = false;
	bool fxaa = false;
	bool glow = false;
	float lookupBlend = 0.0f;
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

	void Resize(int width, int height, int glowSize);
	bool Build_Pipelines(std::string *error = nullptr);
	Render::TextureId Apply(Render::TextureId scene, const W3DLayerPostSettings &settings);
	bool Can_Draw_Into(Render::TextureId texture, int width, int height) const;
	W3DLayerPostCounts Counts() const;
	Render::TextureId Bloom_Target() const { return Targets[Bloom0]; }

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
	Render::TextureId Next_Composite(Render::TextureId current) const;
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
	Render::VertexLayoutId QuadLayout;
	Render::SamplerId LinearClamp;
	std::uint32_t VertexUniformBytes = 0;
	std::uint32_t PixelUniformBytes[ShaderCount] = {};
	bool PipelinesReady = false;
	int Width = 0;
	int Height = 0;
	int GlowSize = 0;
};
