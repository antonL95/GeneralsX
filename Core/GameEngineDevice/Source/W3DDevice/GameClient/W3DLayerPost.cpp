#include "W3DDevice/GameClient/W3DLayerPost.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace
{
const char *const TargetLabels[] = {"post composite", "post bloom 0", "post bloom 1", "post glow 0", "post glow 1", "post glow depth"};
}

W3DLayerPost::W3DLayerPost(Render::Device &device) : Layer(device) {}

W3DLayerPost::~W3DLayerPost()
{
	Release_Targets();
}

const char *W3DLayerPost::Test_Flag_List()
{
	static const char *const flags = std::getenv("GENERALSX_TEST_POST_FLAGS");
	return flags;
}

bool W3DLayerPost::Test_Flags(W3DLayerPostSettings &settings)
{
	const char *const flags = Test_Flag_List();
	if (flags == nullptr)
		return false;
	settings.bloom = std::strstr(flags, "bloom") != nullptr;
	settings.hdr = std::strstr(flags, "hdr") != nullptr;
	settings.fxaa = std::strstr(flags, "fxaa") != nullptr;
	return true;
}

int W3DLayerPost::Target_Width(Target target) const
{
	switch (target)
	{
	case Bloom0:
	case Bloom1:
		return std::max(1, Width / 4);
	case Glow0:
	case Glow1:
	case GlowDepth:
		return GlowSize;
	default:
		return Width;
	}
}

int W3DLayerPost::Target_Height(Target target) const
{
	switch (target)
	{
	case Bloom0:
	case Bloom1:
		return std::max(1, Height / 4);
	case Glow0:
	case Glow1:
	case GlowDepth:
		return GlowSize;
	default:
		return Height;
	}
}

std::uint64_t W3DLayerPost::Target_Bytes(Target target) const
{
	return static_cast<std::uint64_t>(Target_Width(target)) * static_cast<std::uint64_t>(Target_Height(target)) * 4u;
}

void W3DLayerPost::Ensure(Target target)
{
	if (Targets[target] || Target_Width(target) <= 0 || Target_Height(target) <= 0)
		return;
	Render::TextureDesc desc;
	desc.width = static_cast<std::uint32_t>(Target_Width(target));
	desc.height = static_cast<std::uint32_t>(Target_Height(target));
	desc.label = TargetLabels[target];
	if (target == GlowDepth)
	{
		desc.format = Layer.Caps().depth24Stencil8 ? Render::PixelFormat::Depth24Stencil8 : Render::PixelFormat::Depth32FloatStencil8;
		desc.usage = Render::TextureUsage::DepthTarget;
	}
	else
	{
		desc.format = Render::PixelFormat::BGRA8;
		desc.usage = Render::TextureUsage::ColorTarget | Render::TextureUsage::Sampled;
	}
	Targets[target] = Layer.Create_Texture(desc);
}

void W3DLayerPost::Ensure_Targets(const W3DLayerPostSettings &settings)
{
	if (settings.fxaa || settings.lookupBlend > 0.0f)
		Ensure(Composite);
	if (settings.bloom)
	{
		Ensure(Bloom0);
		Ensure(Bloom1);
	}
	if (settings.glow)
	{
		Ensure(Glow0);
		Ensure(Glow1);
		Ensure(GlowDepth);
	}
}

void W3DLayerPost::Release_Targets()
{
	for (Render::TextureId &target : Targets)
	{
		if (target)
			Layer.Release_Texture(target);
		target = {};
	}
}

void W3DLayerPost::Resize(int width, int height, int glowSize)
{
	if (width == Width && height == Height && glowSize == GlowSize)
		return;
	Release_Targets();
	Width = width;
	Height = height;
	GlowSize = glowSize;
}

Render::TextureId W3DLayerPost::Apply(Render::TextureId scene, const W3DLayerPostSettings &settings)
{
	if (Test_Flag_List() != nullptr)
		Ensure_Targets(settings);
	return scene;
}

bool W3DLayerPost::Can_Draw_Into(Render::TextureId texture, int width, int height) const
{
	if (!texture)
		return false;
	for (int index = 0; index < TargetCount; ++index)
	{
		const auto target = static_cast<Target>(index);
		if (target != GlowDepth && Targets[target].value == texture.value)
			return Target_Width(target) == width && Target_Height(target) == height;
	}
	return false;
}

W3DLayerPostCounts W3DLayerPost::Counts() const
{
	W3DLayerPostCounts counts;
	counts.width = Width;
	counts.height = Height;
	counts.glowSize = GlowSize;
	for (int target = 0; target < TargetCount; ++target)
		if (Targets[target])
		{
			++counts.targets;
			counts.bytes += Target_Bytes(static_cast<Target>(target));
		}
	return counts;
}
