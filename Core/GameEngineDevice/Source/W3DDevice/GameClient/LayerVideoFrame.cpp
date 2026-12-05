#include "LayerVideoFrame.h"
#include "WW3D2/RenderTextureConvert.h"

#include <limits>

namespace RetailFX
{
namespace
{

Render::LegacyFormat Legacy_Video_Format(VideoPixelFormat format)
{
	using Render::LegacyFormat;
	switch (format)
	{
	case VideoPixelFormat::Bgra: return LegacyFormat::A8R8G8B8;
	case VideoPixelFormat::Bgrx: return LegacyFormat::X8R8G8B8;
	case VideoPixelFormat::Rgb24:
	case VideoPixelFormat::Bgr24: return LegacyFormat::R8G8B8;
	case VideoPixelFormat::R5G6B5: return LegacyFormat::R5G6B5;
	case VideoPixelFormat::X1R5G5B5: return LegacyFormat::X1R5G5B5;
	}
	return LegacyFormat::Unknown;
}

}

LayerVideoFrame::~LayerVideoFrame()
{
	if (m_texture)
		m_device.Release_Texture(m_texture);
}

bool LayerVideoFrame::Publish(VideoPixelFormat format, std::uint32_t width, std::uint32_t height,
	std::uint32_t storageWidth, std::uint32_t storageHeight, std::uint32_t rowPitch,
	std::span<const std::uint8_t> pixels)
{
	using namespace Render;
	constexpr auto maxBytes = std::numeric_limits<std::uint32_t>::max();
	if (!width || !height || storageWidth < width || storageHeight < height || storageWidth > maxBytes / 4 ||
		storageHeight > maxBytes / (4 * storageWidth))
		return false;

	const auto legacyFormat = Legacy_Video_Format(format);
	const auto sourceBytes = Source_Bytes_Per_Element(legacyFormat);
	if (!sourceBytes || rowPitch < width * sourceBytes ||
		std::uint64_t(height - 1) * rowPitch + width * sourceBytes > pixels.size())
		return false;

	const auto destinationPitch = storageWidth * 4;
	std::vector<std::uint8_t> frame(std::size_t(destinationPitch) * storageHeight);
	if (format == VideoPixelFormat::Rgb24)
	{
		for (std::uint32_t y = 0; y < height; ++y)
		{
			const auto *source = pixels.data() + std::size_t(y) * rowPitch;
			auto *destination = frame.data() + std::size_t(y) * destinationPitch;
			for (std::uint32_t x = 0; x < width; ++x)
			{
				destination[x * 4] = source[x * 3 + 2];
				destination[x * 4 + 1] = source[x * 3 + 1];
				destination[x * 4 + 2] = source[x * 3];
				destination[x * 4 + 3] = 255;
			}
		}
	}
	else
	{
		ConvertSubresourceDesc conversion;
		conversion.sourceFormat = legacyFormat;
		conversion.width = width;
		conversion.height = height;
		conversion.source = pixels.data();
		conversion.sourceRowPitch = rowPitch;
		conversion.destination = frame.data();
		conversion.destinationRowPitch = destinationPitch;
		if (!Convert_Subresource(conversion))
			return false;
	}
	m_frame.swap(frame);
	m_storageWidth = storageWidth;
	m_storageHeight = storageHeight;
	m_visibleUv = {float(width) / storageWidth, float(height) / storageHeight};
	m_pending = true;
	return true;
}

bool LayerVideoFrame::Prepare_Before_Overlay(std::string &error)
{
	using namespace Render;
	error.clear();
	const auto maxTextureSize = m_device.Caps().maxTextureSize;
	if (m_frame.empty() || m_storageWidth > maxTextureSize || m_storageHeight > maxTextureSize)
	{
		error = "Video frame has no supported extent";
		return false;
	}
	if (!m_pending)
		return true;
	if (!m_sampler)
	{
		SamplerDesc sampler;
		sampler.addressU = sampler.addressV = AddressMode::Clamp;
		sampler.minFilter = sampler.magFilter = Filter::Linear;
		sampler.mipFilter = MipFilter::None;
		m_sampler = m_device.Create_Sampler(sampler);
		if (!m_sampler)
		{
			error = "Could not create the video sampler";
			return false;
		}
	}
	if (!m_texture || m_allocated.width != m_storageWidth || m_allocated.height != m_storageHeight)
	{
		TextureDesc desc;
		desc.width = m_storageWidth;
		desc.height = m_storageHeight;
		desc.format = PixelFormat::BGRA8;
		desc.usage = TextureUsage::Sampled | TextureUsage::CopyDestination | TextureUsage::CopySource;
		desc.label = "video frame";
		const auto texture = m_device.Create_Texture(desc);
		if (!texture)
		{
			error = "Could not allocate the video texture";
			return false;
		}
		if (m_texture)
			m_device.Release_Texture(m_texture);
		m_texture = texture;
		m_allocated = desc;
	}
	m_device.Upload_Texture(m_texture, {.width = m_storageWidth, .height = m_storageHeight}, m_frame.data(), m_storageWidth * 4, 0);
	m_pending = false;
	return true;
}

Render::TextureId LayerVideoFrame::Texture() const
{
	return m_pending ? Render::TextureId{} : m_texture;
}

}
