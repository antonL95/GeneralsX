#include "NativeEffectStub.h"

#include <d3d9.h>

#include <atomic>
#include <cstring>

namespace NativeD3D9
{
namespace
{

class DummyDecl final : public IDirect3DVertexDeclaration9
{
public:
	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void **ppvObject) override
	{
		if (ppvObject != nullptr)
			*ppvObject = nullptr;
		return E_NOINTERFACE;
	}
	ULONG STDMETHODCALLTYPE AddRef() override { return ++RefCount; }
	ULONG STDMETHODCALLTYPE Release() override
	{
		const ULONG left = --RefCount;
		if (left == 0)
			delete this;
		return left;
	}
	HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9 **ppDevice) override
	{
		if (ppDevice != nullptr)
			*ppDevice = nullptr;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE GetDeclaration(D3DVERTEXELEMENT9 *, UINT *pNumElements) override
	{
		if (pNumElements != nullptr)
			*pNumElements = 0;
		return D3D_OK;
	}

private:
	std::atomic<ULONG> RefCount{1};
};

class DummyVertexShader final : public IDirect3DVertexShader9
{
public:
	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void **ppvObject) override
	{
		if (ppvObject != nullptr)
			*ppvObject = nullptr;
		return E_NOINTERFACE;
	}
	ULONG STDMETHODCALLTYPE AddRef() override { return ++RefCount; }
	ULONG STDMETHODCALLTYPE Release() override
	{
		const ULONG left = --RefCount;
		if (left == 0)
			delete this;
		return left;
	}
	HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9 **ppDevice) override
	{
		if (ppDevice != nullptr)
			*ppDevice = nullptr;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE GetFunction(void *, UINT *pSizeOfData) override
	{
		if (pSizeOfData != nullptr)
			*pSizeOfData = 0;
		return D3D_OK;
	}

private:
	std::atomic<ULONG> RefCount{1};
};

class DummyPixelShader final : public IDirect3DPixelShader9
{
public:
	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void **ppvObject) override
	{
		if (ppvObject != nullptr)
			*ppvObject = nullptr;
		return E_NOINTERFACE;
	}
	ULONG STDMETHODCALLTYPE AddRef() override { return ++RefCount; }
	ULONG STDMETHODCALLTYPE Release() override
	{
		const ULONG left = --RefCount;
		if (left == 0)
			delete this;
		return left;
	}
	HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9 **ppDevice) override
	{
		if (ppDevice != nullptr)
			*ppDevice = nullptr;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE GetFunction(void *, UINT *pSizeOfData) override
	{
		if (pSizeOfData != nullptr)
			*pSizeOfData = 0;
		return D3D_OK;
	}

private:
	std::atomic<ULONG> RefCount{1};
};

class DummyStateBlock final : public IDirect3DStateBlock9
{
public:
	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void **ppvObject) override
	{
		if (ppvObject != nullptr)
			*ppvObject = nullptr;
		return E_NOINTERFACE;
	}
	ULONG STDMETHODCALLTYPE AddRef() override { return ++RefCount; }
	ULONG STDMETHODCALLTYPE Release() override
	{
		const ULONG left = --RefCount;
		if (left == 0)
			delete this;
		return left;
	}
	HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9 **ppDevice) override
	{
		if (ppDevice != nullptr)
			*ppDevice = nullptr;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE Capture() override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE Apply() override { return D3D_OK; }

private:
	std::atomic<ULONG> RefCount{1};
};

class StubDevice9 final : public IDirect3DDevice9
{
public:
	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void **ppvObject) override
	{
		if (ppvObject != nullptr)
			*ppvObject = nullptr;
		return E_NOINTERFACE;
	}
	ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
	ULONG STDMETHODCALLTYPE Release() override { return 1; }
	HRESULT STDMETHODCALLTYPE TestCooperativeLevel() override { return D3D_OK; }
	UINT STDMETHODCALLTYPE GetAvailableTextureMem() override { return 512u * 1024u * 1024u; }
	HRESULT STDMETHODCALLTYPE EvictManagedResources() override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetDirect3D(IDirect3D9 **ppD3D9) override
	{
		if (ppD3D9 != nullptr)
			*ppD3D9 = nullptr;
		return D3DERR_NOTAVAILABLE;
	}
	HRESULT STDMETHODCALLTYPE GetDeviceCaps(D3DCAPS9 *pCaps) override
	{
		if (pCaps != nullptr)
			std::memset(pCaps, 0, sizeof(*pCaps));
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE GetDisplayMode(UINT, D3DDISPLAYMODE *pMode) override
	{
		if (pMode != nullptr)
			std::memset(pMode, 0, sizeof(*pMode));
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS *pParameters) override
	{
		if (pParameters != nullptr)
			std::memset(pParameters, 0, sizeof(*pParameters));
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetCursorProperties(UINT, UINT, IDirect3DSurface9 *) override { return D3D_OK; }
	void STDMETHODCALLTYPE SetCursorPosition(int, int, DWORD) override {}
	WINBOOL STDMETHODCALLTYPE ShowCursor(WINBOOL) override { return FALSE; }
	HRESULT STDMETHODCALLTYPE CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS *, IDirect3DSwapChain9 **pSwapChain) override
	{
		if (pSwapChain != nullptr)
			*pSwapChain = nullptr;
		return D3DERR_NOTAVAILABLE;
	}
	HRESULT STDMETHODCALLTYPE GetSwapChain(UINT, IDirect3DSwapChain9 **pSwapChain) override
	{
		if (pSwapChain != nullptr)
			*pSwapChain = nullptr;
		return D3DERR_NOTAVAILABLE;
	}
	UINT STDMETHODCALLTYPE GetNumberOfSwapChains() override { return 1; }
	HRESULT STDMETHODCALLTYPE Reset(D3DPRESENT_PARAMETERS *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE Present(const RECT *, const RECT *, HWND, const RGNDATA *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetBackBuffer(UINT, UINT, D3DBACKBUFFER_TYPE, IDirect3DSurface9 **ppBackBuffer) override
	{
		if (ppBackBuffer != nullptr)
			*ppBackBuffer = nullptr;
		return D3DERR_NOTAVAILABLE;
	}
	HRESULT STDMETHODCALLTYPE GetRasterStatus(UINT, D3DRASTER_STATUS *pRasterStatus) override
	{
		if (pRasterStatus != nullptr)
			std::memset(pRasterStatus, 0, sizeof(*pRasterStatus));
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetDialogBoxMode(WINBOOL) override { return D3D_OK; }
	void STDMETHODCALLTYPE SetGammaRamp(UINT, DWORD, const D3DGAMMARAMP *) override {}
	void STDMETHODCALLTYPE GetGammaRamp(UINT, D3DGAMMARAMP *pRamp) override
	{
		if (pRamp != nullptr)
			std::memset(pRamp, 0, sizeof(*pRamp));
	}
	HRESULT STDMETHODCALLTYPE CreateTexture(UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DTexture9 **ppTexture,
		HANDLE *) override
	{
		if (ppTexture != nullptr)
			*ppTexture = nullptr;
		return D3DERR_NOTAVAILABLE;
	}
	HRESULT STDMETHODCALLTYPE CreateVolumeTexture(UINT, UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL,
		IDirect3DVolumeTexture9 **ppVolumeTexture, HANDLE *) override
	{
		if (ppVolumeTexture != nullptr)
			*ppVolumeTexture = nullptr;
		return D3DERR_NOTAVAILABLE;
	}
	HRESULT STDMETHODCALLTYPE CreateCubeTexture(UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DCubeTexture9 **ppCubeTexture,
		HANDLE *) override
	{
		if (ppCubeTexture != nullptr)
			*ppCubeTexture = nullptr;
		return D3DERR_NOTAVAILABLE;
	}
	HRESULT STDMETHODCALLTYPE CreateVertexBuffer(UINT, DWORD, DWORD, D3DPOOL, IDirect3DVertexBuffer9 **ppVertexBuffer,
		HANDLE *) override
	{
		if (ppVertexBuffer != nullptr)
			*ppVertexBuffer = nullptr;
		return D3DERR_NOTAVAILABLE;
	}
	HRESULT STDMETHODCALLTYPE CreateIndexBuffer(UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DIndexBuffer9 **ppIndexBuffer,
		HANDLE *) override
	{
		if (ppIndexBuffer != nullptr)
			*ppIndexBuffer = nullptr;
		return D3DERR_NOTAVAILABLE;
	}
	HRESULT STDMETHODCALLTYPE CreateRenderTarget(UINT, UINT, D3DFORMAT, D3DMULTISAMPLE_TYPE, DWORD, WINBOOL,
		IDirect3DSurface9 **ppSurface, HANDLE *) override
	{
		if (ppSurface != nullptr)
			*ppSurface = nullptr;
		return D3DERR_NOTAVAILABLE;
	}
	HRESULT STDMETHODCALLTYPE CreateDepthStencilSurface(UINT, UINT, D3DFORMAT, D3DMULTISAMPLE_TYPE, DWORD, WINBOOL,
		IDirect3DSurface9 **ppSurface, HANDLE *) override
	{
		if (ppSurface != nullptr)
			*ppSurface = nullptr;
		return D3DERR_NOTAVAILABLE;
	}
	HRESULT STDMETHODCALLTYPE UpdateSurface(IDirect3DSurface9 *, const RECT *, IDirect3DSurface9 *, const POINT *) override
	{
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE UpdateTexture(IDirect3DBaseTexture9 *, IDirect3DBaseTexture9 *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetRenderTargetData(IDirect3DSurface9 *, IDirect3DSurface9 *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetFrontBufferData(UINT, IDirect3DSurface9 *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE StretchRect(IDirect3DSurface9 *, const RECT *, IDirect3DSurface9 *, const RECT *,
		D3DTEXTUREFILTERTYPE) override
	{
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE ColorFill(IDirect3DSurface9 *, const RECT *, D3DCOLOR) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE CreateOffscreenPlainSurface(UINT, UINT, D3DFORMAT, D3DPOOL, IDirect3DSurface9 **ppSurface,
		HANDLE *) override
	{
		if (ppSurface != nullptr)
			*ppSurface = nullptr;
		return D3DERR_NOTAVAILABLE;
	}
	HRESULT STDMETHODCALLTYPE SetRenderTarget(DWORD, IDirect3DSurface9 *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetRenderTarget(DWORD, IDirect3DSurface9 **ppRenderTarget) override
	{
		if (ppRenderTarget != nullptr)
			*ppRenderTarget = nullptr;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetDepthStencilSurface(IDirect3DSurface9 *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetDepthStencilSurface(IDirect3DSurface9 **ppZStencilSurface) override
	{
		if (ppZStencilSurface != nullptr)
			*ppZStencilSurface = nullptr;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE BeginScene() override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE EndScene() override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE Clear(DWORD, const D3DRECT *, DWORD, D3DCOLOR, float, DWORD) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE SetTransform(D3DTRANSFORMSTATETYPE, const D3DMATRIX *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetTransform(D3DTRANSFORMSTATETYPE, D3DMATRIX *pMatrix) override
	{
		if (pMatrix != nullptr)
			std::memset(pMatrix, 0, sizeof(*pMatrix));
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE MultiplyTransform(D3DTRANSFORMSTATETYPE, const D3DMATRIX *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE SetViewport(const D3DVIEWPORT9 *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetViewport(D3DVIEWPORT9 *pViewport) override
	{
		if (pViewport != nullptr)
			std::memset(pViewport, 0, sizeof(*pViewport));
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetMaterial(const D3DMATERIAL9 *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetMaterial(D3DMATERIAL9 *pMaterial) override
	{
		if (pMaterial != nullptr)
			std::memset(pMaterial, 0, sizeof(*pMaterial));
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetLight(DWORD, const D3DLIGHT9 *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetLight(DWORD, D3DLIGHT9 *pLight) override
	{
		if (pLight != nullptr)
			std::memset(pLight, 0, sizeof(*pLight));
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE LightEnable(DWORD, WINBOOL) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetLightEnable(DWORD, WINBOOL *pEnable) override
	{
		if (pEnable != nullptr)
			*pEnable = FALSE;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetClipPlane(DWORD, const float *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetClipPlane(DWORD, float *pPlane) override
	{
		if (pPlane != nullptr)
			std::memset(pPlane, 0, sizeof(float) * 4);
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetRenderState(D3DRENDERSTATETYPE, DWORD) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetRenderState(D3DRENDERSTATETYPE, DWORD *pValue) override
	{
		if (pValue != nullptr)
			*pValue = 0;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE CreateStateBlock(D3DSTATEBLOCKTYPE, IDirect3DStateBlock9 **ppSB) override
	{
		if (ppSB != nullptr)
			*ppSB = new DummyStateBlock();
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE BeginStateBlock() override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE EndStateBlock(IDirect3DStateBlock9 **ppSB) override
	{
		if (ppSB != nullptr)
			*ppSB = new DummyStateBlock();
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetClipStatus(const D3DCLIPSTATUS9 *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetClipStatus(D3DCLIPSTATUS9 *pClipStatus) override
	{
		if (pClipStatus != nullptr)
			std::memset(pClipStatus, 0, sizeof(*pClipStatus));
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE GetTexture(DWORD, IDirect3DBaseTexture9 **ppTexture) override
	{
		if (ppTexture != nullptr)
			*ppTexture = nullptr;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetTexture(DWORD, IDirect3DBaseTexture9 *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetTextureStageState(DWORD, D3DTEXTURESTAGESTATETYPE, DWORD *pValue) override
	{
		if (pValue != nullptr)
			*pValue = 0;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetTextureStageState(DWORD, D3DTEXTURESTAGESTATETYPE, DWORD) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetSamplerState(DWORD, D3DSAMPLERSTATETYPE, DWORD *pValue) override
	{
		if (pValue != nullptr)
			*pValue = 0;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetSamplerState(DWORD, D3DSAMPLERSTATETYPE, DWORD) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE ValidateDevice(DWORD *pNumPasses) override
	{
		if (pNumPasses != nullptr)
			*pNumPasses = 1;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetPaletteEntries(UINT, const PALETTEENTRY *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetPaletteEntries(UINT, PALETTEENTRY *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE SetCurrentTexturePalette(UINT) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetCurrentTexturePalette(UINT *PaletteNumber) override
	{
		if (PaletteNumber != nullptr)
			*PaletteNumber = 0;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetScissorRect(const RECT *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetScissorRect(RECT *pRect) override
	{
		if (pRect != nullptr)
			std::memset(pRect, 0, sizeof(*pRect));
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetSoftwareVertexProcessing(WINBOOL) override { return D3D_OK; }
	WINBOOL STDMETHODCALLTYPE GetSoftwareVertexProcessing() override { return FALSE; }
	HRESULT STDMETHODCALLTYPE SetNPatchMode(float) override { return D3D_OK; }
	float STDMETHODCALLTYPE GetNPatchMode() override { return 0.0f; }
	HRESULT STDMETHODCALLTYPE DrawPrimitive(D3DPRIMITIVETYPE, UINT, UINT) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE DrawIndexedPrimitive(D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE DrawPrimitiveUP(D3DPRIMITIVETYPE, UINT, const void *, UINT) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE, UINT, UINT, UINT, const void *, D3DFORMAT, const void *,
		UINT) override
	{
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE ProcessVertices(UINT, UINT, UINT, IDirect3DVertexBuffer9 *, IDirect3DVertexDeclaration9 *,
		DWORD) override
	{
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE CreateVertexDeclaration(const D3DVERTEXELEMENT9 *, IDirect3DVertexDeclaration9 **declaration) override
	{
		if (declaration != nullptr)
			*declaration = new DummyDecl();
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetVertexDeclaration(IDirect3DVertexDeclaration9 *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetVertexDeclaration(IDirect3DVertexDeclaration9 **ppDecl) override
	{
		if (ppDecl != nullptr)
			*ppDecl = nullptr;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetFVF(DWORD) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetFVF(DWORD *pFVF) override
	{
		if (pFVF != nullptr)
			*pFVF = 0;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE CreateVertexShader(const DWORD *, IDirect3DVertexShader9 **shader) override
	{
		if (shader != nullptr)
			*shader = new DummyVertexShader();
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetVertexShader(IDirect3DVertexShader9 *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetVertexShader(IDirect3DVertexShader9 **ppShader) override
	{
		if (ppShader != nullptr)
			*ppShader = nullptr;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetVertexShaderConstantF(UINT, const float *, UINT) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetVertexShaderConstantF(UINT, float *pConstantData, UINT Vector4fCount) override
	{
		if (pConstantData != nullptr && Vector4fCount > 0)
			std::memset(pConstantData, 0, static_cast<std::size_t>(Vector4fCount) * 4u * sizeof(float));
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetVertexShaderConstantI(UINT, const int *, UINT) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetVertexShaderConstantI(UINT, int *pConstantData, UINT Vector4iCount) override
	{
		if (pConstantData != nullptr && Vector4iCount > 0)
			std::memset(pConstantData, 0, static_cast<std::size_t>(Vector4iCount) * 4u * sizeof(int));
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetVertexShaderConstantB(UINT, const WINBOOL *, UINT) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetVertexShaderConstantB(UINT, WINBOOL *pConstantData, UINT BoolCount) override
	{
		if (pConstantData != nullptr && BoolCount > 0)
			std::memset(pConstantData, 0, static_cast<std::size_t>(BoolCount) * sizeof(WINBOOL));
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetStreamSource(UINT, IDirect3DVertexBuffer9 *, UINT, UINT) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetStreamSource(UINT, IDirect3DVertexBuffer9 **ppStreamData, UINT *OffsetInBytes,
		UINT *pStride) override
	{
		if (ppStreamData != nullptr)
			*ppStreamData = nullptr;
		if (OffsetInBytes != nullptr)
			*OffsetInBytes = 0;
		if (pStride != nullptr)
			*pStride = 0;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetStreamSourceFreq(UINT, UINT) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetStreamSourceFreq(UINT, UINT *Divider) override
	{
		if (Divider != nullptr)
			*Divider = 1;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetIndices(IDirect3DIndexBuffer9 *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetIndices(IDirect3DIndexBuffer9 **ppIndexData) override
	{
		if (ppIndexData != nullptr)
			*ppIndexData = nullptr;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE CreatePixelShader(const DWORD *, IDirect3DPixelShader9 **shader) override
	{
		if (shader != nullptr)
			*shader = new DummyPixelShader();
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetPixelShader(IDirect3DPixelShader9 *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetPixelShader(IDirect3DPixelShader9 **ppShader) override
	{
		if (ppShader != nullptr)
			*ppShader = nullptr;
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetPixelShaderConstantF(UINT, const float *, UINT) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetPixelShaderConstantF(UINT, float *pConstantData, UINT Vector4fCount) override
	{
		if (pConstantData != nullptr && Vector4fCount > 0)
			std::memset(pConstantData, 0, static_cast<std::size_t>(Vector4fCount) * 4u * sizeof(float));
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetPixelShaderConstantI(UINT, const int *, UINT) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetPixelShaderConstantI(UINT, int *pConstantData, UINT Vector4iCount) override
	{
		if (pConstantData != nullptr && Vector4iCount > 0)
			std::memset(pConstantData, 0, static_cast<std::size_t>(Vector4iCount) * 4u * sizeof(int));
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE SetPixelShaderConstantB(UINT, const WINBOOL *, UINT) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE GetPixelShaderConstantB(UINT, WINBOOL *pConstantData, UINT BoolCount) override
	{
		if (pConstantData != nullptr && BoolCount > 0)
			std::memset(pConstantData, 0, static_cast<std::size_t>(BoolCount) * sizeof(WINBOOL));
		return D3D_OK;
	}
	HRESULT STDMETHODCALLTYPE DrawRectPatch(UINT, const float *, const D3DRECTPATCH_INFO *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE DrawTriPatch(UINT, const float *, const D3DTRIPATCH_INFO *) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE DeletePatch(UINT) override { return D3D_OK; }
	HRESULT STDMETHODCALLTYPE CreateQuery(D3DQUERYTYPE, IDirect3DQuery9 **ppQuery) override
	{
		if (ppQuery != nullptr)
			*ppQuery = nullptr;
		return D3DERR_NOTAVAILABLE;
	}
};

}

void *Get_Effect_Device()
{
	static StubDevice9 device;
	return static_cast<IDirect3DDevice9 *>(&device);
}

void *Create_Effect_Shader(bool vertex)
{
	if (vertex)
		return static_cast<IDirect3DVertexShader9 *>(new DummyVertexShader());
	return static_cast<IDirect3DPixelShader9 *>(new DummyPixelShader());
}

}
