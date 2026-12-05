#pragma once

#include "WW3D2/RenderTextureDirtyRect.h"

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace RetailFX
{

class LayerGlyphPage
{
public:
	explicit LayerGlyphPage(Render::Device &device);
	~LayerGlyphPage();
	LayerGlyphPage(const LayerGlyphPage &) = delete;
	LayerGlyphPage &operator=(const LayerGlyphPage &) = delete;

	bool Resize(std::uint32_t width, std::uint32_t height);
	bool Write(const Render::TextureRegion &region, std::span<const std::uint8_t> packed, std::uint32_t sourceRowPitch);
	bool Prepare_Before_Overlay(std::string &error);
	Render::TextureId Texture() const;
	Render::SamplerId Sampler() const { return m_sampler; }

private:
	Render::Device &m_device;
	Render::TextureDesc m_desc;
	Render::DirtyRectAccumulator m_dirty;
	std::vector<std::uint8_t> m_packed;
	Render::TextureId m_texture;
	Render::SamplerId m_sampler;
};

}
