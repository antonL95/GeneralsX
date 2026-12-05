#pragma once

#include "W3DDevice/Common/RadarLayer.h"

#include <array>
#include <functional>
#include <span>

namespace RetailFX
{

enum class RadarShroud : std::uint8_t
{
	Hidden,
	Alpha,
	Multiply,
};

struct RadarImage
{
	Render::TextureId texture;
	Render::SamplerId sampler;
	bool flipV;
	bool multiply;
};

class LayerRadarTextures
{
public:
	explicit LayerRadarTextures(Render::Device &device) : m_device(device) {}
	~LayerRadarTextures();
	LayerRadarTextures(const LayerRadarTextures &) = delete;
	LayerRadarTextures &operator=(const LayerRadarTextures &) = delete;

	bool Configure(RadarLayer layer, std::uint32_t width, std::uint32_t height, Render::LegacyFormat format);
	bool Write(RadarLayer layer, const Render::TextureRegion &region, std::uint32_t rowPitch,
		std::span<const std::uint8_t> pixels);
	bool Prepare_Before_Overlay(bool generatedTerrain, RadarShroud shroud, std::string &error);
	bool Prepare_Source(RadarLayer layer, std::string &error);
	Render::TextureId Texture(RadarLayer layer) const;
	Render::SamplerId Sampler() const { return m_sampler; }
	bool Draw_Images(Render::TextureId mapArt, Render::SamplerId mapArtSampler, RadarShroud shroud,
		const std::function<bool(const RadarImage &)> &draw) const;

private:
	struct ImageSource
	{
		Render::LegacyFormat format = Render::LegacyFormat::Unknown;
		Render::TextureDesc desc;
		Render::DirtyRectAccumulator dirty;
		std::vector<std::uint8_t> pixels;
		Render::TextureId texture;
		std::uint32_t textureWidth = 0;
		std::uint32_t textureHeight = 0;
	};

	bool Prepare_Image(RadarLayer layer, std::string &error);
	bool Prepare_Sampler(std::string &error);

	Render::Device &m_device;
	std::array<ImageSource, static_cast<std::size_t>(RadarLayer::Count)> m_images;
	Render::SamplerId m_sampler;
};

}
