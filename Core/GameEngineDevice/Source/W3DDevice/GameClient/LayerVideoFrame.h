#pragma once

#include "WW3D2/RenderDevice.h"

#include <array>
#include <span>
#include <vector>

namespace RetailFX
{

enum class VideoPixelFormat : std::uint8_t
{
	Bgra,
	Bgrx,
	Rgb24,
	Bgr24,
	R5G6B5,
	X1R5G5B5,
};

class LayerVideoFrame
{
public:
	explicit LayerVideoFrame(Render::Device &device) : m_device(device) {}
	~LayerVideoFrame();
	LayerVideoFrame(const LayerVideoFrame &) = delete;
	LayerVideoFrame &operator=(const LayerVideoFrame &) = delete;

	bool Publish(VideoPixelFormat format, std::uint32_t width, std::uint32_t height,
		std::uint32_t storageWidth, std::uint32_t storageHeight, std::uint32_t rowPitch,
		std::span<const std::uint8_t> pixels);
	bool Prepare_Before_Overlay(std::string &error);
	Render::TextureId Texture() const;
	Render::SamplerId Sampler() const { return m_sampler; }
	std::array<float, 2> Visible_UV() const { return m_visibleUv; }

private:
	Render::Device &m_device;
	std::vector<std::uint8_t> m_frame;
	std::array<float, 2> m_visibleUv{};
	std::uint32_t m_storageWidth = 0;
	std::uint32_t m_storageHeight = 0;
	Render::TextureDesc m_allocated;
	Render::TextureId m_texture;
	Render::SamplerId m_sampler;
	bool m_pending = false;
};

}
