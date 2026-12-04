#include "RenderDevice.h"

namespace Render
{
#if defined(GENERALSX_RENDER_METAL)
std::unique_ptr<Device> Create_Metal_Device(void *nativeWindow, bool offscreen, std::string *error);
#endif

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
		return false;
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
