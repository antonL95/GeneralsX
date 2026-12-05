#pragma once

#include "WW3D2/RenderDevice.h"

#include <cstdint>

struct W3DLayerPostSettings
{
	bool bloom = false;
	bool hdr = false;
	bool fxaa = false;
	bool glow = false;
	float lookupBlend = 0.0f;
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
	Render::TextureId Apply(Render::TextureId scene, const W3DLayerPostSettings &settings);
	bool Can_Draw_Into(Render::TextureId texture, int width, int height) const;
	W3DLayerPostCounts Counts() const;

	static bool Test_Flags(W3DLayerPostSettings &settings);

private:
	static const char *Test_Flag_List();

	enum Target
	{
		Composite,
		Bloom0,
		Bloom1,
		Glow0,
		Glow1,
		GlowDepth,
		TargetCount
	};

	void Ensure(Target target);
	void Ensure_Targets(const W3DLayerPostSettings &settings);
	void Release_Targets();
	std::uint64_t Target_Bytes(Target target) const;
	int Target_Width(Target target) const;
	int Target_Height(Target target) const;

	Render::Device &Layer;
	Render::TextureId Targets[TargetCount] = {};
	int Width = 0;
	int Height = 0;
	int GlowSize = 0;
};
