#if __has_include("LayerUiBatch.h")

#include "LayerGlyphPage.h"
#include "LayerUiBatch.h"

#include <SDL3/SDL.h>
#include <d3d9.h>
#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <thread>

namespace
{

constexpr std::uint32_t size = 4;
constexpr std::uint32_t tint = 0xff5a7896u;
constexpr std::array<std::uint8_t, 2> glyph{0xff, 0x7f};
constexpr std::array<std::uint8_t, 3> tintedBgr{70, 56, 42};
using Pixel = std::array<std::uint8_t, 4>;

struct Release
{
	template<typename T>
	void operator()(T *value) const { value->Release(); }
};

struct SdlVideo
{
	~SdlVideo() { SDL_QuitSubSystem(SDL_INIT_VIDEO); }
};

void Sample_Dxvk(const char *library, Pixel &pixel)
{
	ASSERT_TRUE(SDL_InitSubSystem(SDL_INIT_VIDEO)) << SDL_GetError();
	const SdlVideo video;
	const std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
		SDL_CreateWindow("Glyph sampling test", size, size, SDL_WINDOW_HIDDEN | SDL_WINDOW_VULKAN), SDL_DestroyWindow);
	ASSERT_TRUE(window) << SDL_GetError();
	const std::unique_ptr<SDL_SharedObject, decltype(&SDL_UnloadObject)> dxvk(SDL_LoadObject(library), SDL_UnloadObject);
	ASSERT_TRUE(dxvk) << SDL_GetError();
	using CreateD3d9 = IDirect3D9 *(WINAPI *)(UINT);
	const auto create = reinterpret_cast<CreateD3d9>(SDL_LoadFunction(dxvk.get(), "Direct3DCreate9"));
	ASSERT_TRUE(create) << SDL_GetError();
	const std::unique_ptr<IDirect3D9, Release> d3d(create(D3D_SDK_VERSION));
	ASSERT_TRUE(d3d);

	D3DPRESENT_PARAMETERS presentation{};
	presentation.BackBufferWidth = presentation.BackBufferHeight = size;
	presentation.BackBufferFormat = D3DFMT_X8R8G8B8;
	presentation.BackBufferCount = 1;
	presentation.SwapEffect = D3DSWAPEFFECT_DISCARD;
	presentation.hDeviceWindow = reinterpret_cast<HWND>(window.get());
	presentation.Windowed = TRUE;
	IDirect3DDevice9 *rawDevice = nullptr;
	ASSERT_TRUE(SUCCEEDED(d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, presentation.hDeviceWindow,
		D3DCREATE_HARDWARE_VERTEXPROCESSING, &presentation, &rawDevice)));
	const std::unique_ptr<IDirect3DDevice9, Release> device(rawDevice);

	IDirect3DTexture9 *rawSource = nullptr;
	ASSERT_TRUE(SUCCEEDED(device->CreateTexture(1, 1, 1, 0, D3DFMT_A4R4G4B4, D3DPOOL_MANAGED, &rawSource, nullptr)));
	const std::unique_ptr<IDirect3DTexture9, Release> source(rawSource);
	D3DLOCKED_RECT locked{};
	ASSERT_TRUE(SUCCEEDED(source->LockRect(0, &locked, nullptr, 0)));
	std::memcpy(locked.pBits, glyph.data(), glyph.size());
	ASSERT_TRUE(SUCCEEDED(source->UnlockRect(0)));

	IDirect3DSurface9 *rawTarget = nullptr;
	ASSERT_TRUE(SUCCEEDED(device->CreateRenderTarget(size, size, D3DFMT_A8R8G8B8,
		D3DMULTISAMPLE_NONE, 0, FALSE, &rawTarget, nullptr)));
	const std::unique_ptr<IDirect3DSurface9, Release> target(rawTarget);
	ASSERT_TRUE(SUCCEEDED(device->SetRenderTarget(0, target.get())));
	ASSERT_TRUE(SUCCEEDED(device->SetDepthStencilSurface(nullptr)));
	ASSERT_TRUE(SUCCEEDED(device->SetTexture(0, source.get())));
	ASSERT_TRUE(SUCCEEDED(device->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1)));
	ASSERT_TRUE(SUCCEEDED(device->SetRenderState(D3DRS_ZENABLE, FALSE)));
	ASSERT_TRUE(SUCCEEDED(device->SetRenderState(D3DRS_LIGHTING, FALSE)));
	ASSERT_TRUE(SUCCEEDED(device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE)));
	ASSERT_TRUE(SUCCEEDED(device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE)));
	ASSERT_TRUE(SUCCEEDED(device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA)));
	ASSERT_TRUE(SUCCEEDED(device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA)));
	ASSERT_TRUE(SUCCEEDED(device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT)));
	ASSERT_TRUE(SUCCEEDED(device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT)));
	ASSERT_TRUE(SUCCEEDED(device->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE)));
	ASSERT_TRUE(SUCCEEDED(device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE)));
	ASSERT_TRUE(SUCCEEDED(device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE)));
	ASSERT_TRUE(SUCCEEDED(device->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE)));
	ASSERT_TRUE(SUCCEEDED(device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE)));
	ASSERT_TRUE(SUCCEEDED(device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE)));
	ASSERT_TRUE(SUCCEEDED(device->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE)));
	ASSERT_TRUE(SUCCEEDED(device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE)));

	struct Vertex
	{
		float x, y, z, rhw;
		std::uint32_t argb;
		float u, v;
	};
	constexpr float edge = size - 0.5f;
	constexpr Vertex quad[] = {{-0.5f, -0.5f, 0, 1, tint, 0, 0}, {edge, -0.5f, 0, 1, tint, 1, 0},
		{-0.5f, edge, 0, 1, tint, 0, 1}, {edge, edge, 0, 1, tint, 1, 1}};
	ASSERT_TRUE(SUCCEEDED(device->Clear(0, nullptr, D3DCLEAR_TARGET, 0xff000000u, 1, 0)));
	ASSERT_TRUE(SUCCEEDED(device->BeginScene()));
	const auto draw = device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(Vertex));
	ASSERT_TRUE(SUCCEEDED(device->EndScene()));
	ASSERT_TRUE(SUCCEEDED(draw));

	IDirect3DSurface9 *rawReadback = nullptr;
	ASSERT_TRUE(SUCCEEDED(device->CreateOffscreenPlainSurface(size, size, D3DFMT_A8R8G8B8,
		D3DPOOL_SYSTEMMEM, &rawReadback, nullptr)));
	const std::unique_ptr<IDirect3DSurface9, Release> readback(rawReadback);
	ASSERT_TRUE(SUCCEEDED(device->GetRenderTargetData(target.get(), readback.get())));
	ASSERT_TRUE(SUCCEEDED(readback->LockRect(&locked, nullptr, D3DLOCK_READONLY)));
	std::memcpy(pixel.data(), static_cast<std::uint8_t *>(locked.pBits) + 2 * locked.Pitch + 2 * sizeof(Pixel), sizeof(Pixel));
	ASSERT_TRUE(SUCCEEDED(readback->UnlockRect()));
}

void Sample_Layer(Pixel &pixel)
{
	using namespace Render;
	using namespace RetailFX;
	std::string error;
	auto device = Create_Offscreen_Device(Backend::Vulkan, &error);
	ASSERT_TRUE(device) << error;
	LayerGlyphPage page(*device);
	ASSERT_TRUE(page.Resize(1, 1));
	ASSERT_TRUE(page.Write({.width = 1, .height = 1}, glyph, glyph.size()));
	ASSERT_TRUE(page.Prepare_Before_Overlay(error)) << error;
	TextureDesc desc;
	desc.width = desc.height = size;
	desc.format = PixelFormat::BGRA8;
	desc.usage = TextureUsage::ColorTarget | TextureUsage::CopySource;
	const auto target = device->Create_Texture(desc);
	ASSERT_TRUE(target);
	LayerUiBatchPass renderer(*device, desc.format);
	LayerUiBatch batch;
	constexpr float bias = 2.0f * ViewportPixelCenterShift / size;
	batch.vertices = {{{-1 - bias, 1 + bias, 0}, {0, 0}, tint}, {{1 - bias, 1 + bias, 0}, {1, 0}, tint},
		{{-1 - bias, -1 + bias, 0}, {0, 1}, tint}, {{1 - bias, -1 + bias, 0}, {1, 1}, tint}};
	batch.indices = {0, 1, 2, 1, 3, 2};
	batch.resolvePreparedTexture = [&page] { return page.Texture(); };
	batch.sampler = page.Sampler();
	device->Begin_Frame();
	PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = target;
	pass.color[0].load = LoadAction::Clear;
	pass.color[0].clearColor[3] = 1;
	device->Begin_Pass(pass);
	const bool drawn = renderer.Draw(batch, size, size, error);
	device->End_Pass();
	device->End_Frame();
	ASSERT_TRUE(drawn) << error;
	const auto read = device->Read_Texture(target, {.x = 2, .y = 2, .width = 1, .height = 1});
	ASSERT_TRUE(read);
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (!device->Readback_Ready(read))
	{
		ASSERT_LT(std::chrono::steady_clock::now(), deadline) << "Layer glyph readback timed out";
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
	ASSERT_TRUE(device->Take_Readback(read, pixel.data(), pixel.size()));
}

TEST(RenderLegacyGlyphSample, MatchesTintedDxvkA4R4G4B4)
{
	const char *library = std::getenv("GENERALSX_TEST_DXVK_D3D9");
	if (!library || !*library)
		GTEST_SKIP() << "Set GENERALSX_TEST_DXVK_D3D9 to the native DXVK D3D9 library and run under Xvfb";
	Pixel old{};
	Pixel layer{};
	ASSERT_NO_FATAL_FAILURE(Sample_Dxvk(library, old));
	ASSERT_NO_FATAL_FAILURE(Sample_Layer(layer));
	for (std::size_t channel = 0; channel < tintedBgr.size(); ++channel)
	{
		EXPECT_EQ(old[channel], tintedBgr[channel]) << channel;
		EXPECT_EQ(layer[channel], old[channel]) << channel;
	}
}

}
#endif
