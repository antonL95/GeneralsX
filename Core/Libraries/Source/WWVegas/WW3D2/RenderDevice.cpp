#include "RenderDevice.h"

namespace Render
{
#if defined(GENERALSX_RENDER_METAL)
std::unique_ptr<Device> Create_Metal_Device(void *nativeWindow, bool offscreen, std::string *error);
#endif
#if defined(GENERALSX_RENDER_VULKAN)
std::unique_ptr<Device> Create_Vulkan_Device(void *nativeWindow, bool offscreen, std::string *error);
#endif

FormatInfo Format_Info(PixelFormat format)
{
	switch (format)
	{
	case PixelFormat::Undefined:
		return {1, 1, 0, false, false};
	case PixelFormat::R8:
	case PixelFormat::A8:
		return {1, 1, 1, false, false};
	case PixelFormat::RG8Snorm:
		return {1, 1, 2, false, false};
	case PixelFormat::RGBA8:
	case PixelFormat::BGRA8:
	case PixelFormat::BGRX8:
	case PixelFormat::RGBA8Snorm:
	case PixelFormat::R32Float:
		return {1, 1, 4, false, false};
	case PixelFormat::BGR5A1:
	case PixelFormat::BGR5X1:
	case PixelFormat::B5G6R5:
		return {1, 1, 2, false, false};
	case PixelFormat::RGBA16Float:
		return {1, 1, 8, false, false};
	case PixelFormat::RGBA32Float:
		return {1, 1, 16, false, false};
	case PixelFormat::BC1:
		return {4, 4, 8, false, false};
	case PixelFormat::BC2:
	case PixelFormat::BC3:
		return {4, 4, 16, false, false};
	case PixelFormat::Depth16:
		return {1, 1, 2, true, false};
	case PixelFormat::Depth32Float:
		return {1, 1, 4, true, false};
	case PixelFormat::Depth32FloatStencil8:
		return {1, 1, 8, true, true};
	case PixelFormat::Depth24Stencil8:
		return {1, 1, 4, true, true};
	}
	return {1, 1, 0, false, false};
}

bool Backend_Available(Backend backend)
{
	switch (backend)
	{
	case Backend::Metal:
#if defined(GENERALSX_RENDER_METAL)
		return true;
#else
		return false;
#endif
	case Backend::Vulkan:
#if defined(GENERALSX_RENDER_VULKAN)
		return true;
#else
		return false;
#endif
	}
	return false;
}

namespace
{
std::unique_ptr<Device> Create(Backend backend, void *nativeWindow, bool offscreen, std::string *error)
{
#if defined(GENERALSX_RENDER_METAL)
	if (backend == Backend::Metal)
		return Create_Metal_Device(nativeWindow, offscreen, error);
#else
	(void)nativeWindow;
	(void)offscreen;
#endif
#if defined(GENERALSX_RENDER_VULKAN)
	if (backend == Backend::Vulkan)
		return Create_Vulkan_Device(nativeWindow, offscreen, error);
#endif
	if (error)
		*error = backend == Backend::Metal ? "the Metal backend is not built" : "the Vulkan backend is not built";
	return nullptr;
}
}

std::unique_ptr<Device> Create_Device(Backend backend, void *nativeWindow, std::string *error)
{
	return Create(backend, nativeWindow, false, error);
}

std::unique_ptr<Device> Create_Offscreen_Device(Backend backend, std::string *error)
{
	return Create(backend, nullptr, true, error);
}
}
