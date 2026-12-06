#include "NativeResources.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <cstring>

namespace
{

const GUID TrackerGuid = {0x12345678u, 0x1234u, 0x5678u, {0x9au, 0xbcu, 0xdeu, 0xf0u, 0x11u, 0x22u, 0x33u, 0x44u}};
const GUID TestTexture8Guid = {0xE4CDD575u, 0x2866u, 0x4F01u, {0xB1u, 0x2Eu, 0x7Eu, 0xECu, 0xE1u, 0xECu, 0x93u, 0x58u}};
const GUID TestCubeTexture8Guid = {0x3EE5B968u, 0x2ACAu, 0x4C34u, {0x8Bu, 0xB5u, 0x7Eu, 0x0Cu, 0x3Du, 0x19u, 0xB7u, 0x50u}};

class DestructionTracker final : public IUnknown
{
public:
	explicit DestructionTracker(bool &destroyed) : Destroyed(destroyed) {}

	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void **object) override
	{
		if (object != nullptr)
			*object = nullptr;
		return E_NOINTERFACE;
	}

	ULONG STDMETHODCALLTYPE AddRef() override { return ++RefCount; }

	ULONG STDMETHODCALLTYPE Release() override
	{
		const ULONG left = --RefCount;
		if (left == 0)
		{
			Destroyed = true;
			delete this;
		}
		return left;
	}

private:
	ULONG RefCount = 1;
	bool &Destroyed;
};

TEST(RenderNativeResources, Texture2DLockCopyAndPrivateDataLifecycle)
{
	IDirect3DTexture8 *source = NativeD3D8::Create_Texture2D(4, 4, 0, 0, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM);
	IDirect3DTexture8 *target = NativeD3D8::Create_Texture2D(4, 4, 0, 0, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT);
	ASSERT_NE(source, nullptr);
	ASSERT_NE(target, nullptr);
	EXPECT_EQ(source->GetLevelCount(), 3u);
	EXPECT_EQ(source->GetType(), D3DRTYPE_TEXTURE);

	bool destroyed = false;
	auto *tracker = new DestructionTracker(destroyed);
	ASSERT_EQ(target->SetPrivateData(TrackerGuid, tracker, sizeof(IUnknown *), D3DSPD_IUNKNOWN), D3D_OK);
	tracker->Release();
	EXPECT_FALSE(destroyed);

	D3DLOCKED_RECT locked{};
	ASSERT_EQ(source->LockRect(0, &locked, nullptr, 0), D3D_OK);
	EXPECT_EQ(locked.Pitch, 16);
	auto *pixels = static_cast<std::uint8_t *>(locked.pBits);
	for (std::size_t i = 0; i < 64; ++i)
		pixels[i] = static_cast<std::uint8_t>(i * 3u + 1u);
	ASSERT_EQ(source->UnlockRect(0), D3D_OK);

	ASSERT_EQ(NativeD3D8::Copy_Texture(source, target), D3D_OK);

	IDirect3DSurface8 *surface = nullptr;
	ASSERT_EQ(target->GetSurfaceLevel(0, &surface), D3D_OK);
	IDirect3DTexture8 *container = nullptr;
	ASSERT_EQ(surface->GetContainer(TestTexture8Guid, reinterpret_cast<void **>(&container)), D3D_OK);
	EXPECT_EQ(container, target);
	container->Release();

	RECT subRect{1, 2, 3, 4};
	ASSERT_EQ(surface->LockRect(&locked, &subRect, D3DLOCK_READONLY), D3D_OK);
	const auto *sub = static_cast<const std::uint8_t *>(locked.pBits);
	const std::size_t expectedOffset = 2u * 16u + 1u * 4u;
	EXPECT_EQ(sub[0], static_cast<std::uint8_t>(expectedOffset * 3u + 1u));
	ASSERT_EQ(surface->UnlockRect(), D3D_OK);
	surface->Release();

	source->Release();
	EXPECT_FALSE(destroyed);
	target->Release();
	EXPECT_TRUE(destroyed);
}

TEST(RenderNativeResources, BlockCompressedCubeVolumeAndBuffers)
{
	IDirect3DTexture8 *dxt = NativeD3D8::Create_Texture2D(8, 8, 1, 0, D3DFMT_DXT1, D3DPOOL_MANAGED);
	ASSERT_NE(dxt, nullptr);
	D3DSURFACE_DESC desc{};
	ASSERT_EQ(dxt->GetLevelDesc(0, &desc), D3D_OK);
	EXPECT_EQ(desc.Size, 32u);
	dxt->Release();

	IDirect3DCubeTexture8 *cube = NativeD3D8::Create_Cube_Texture(4, 1, 0, D3DFMT_A1R5G5B5, D3DPOOL_MANAGED);
	ASSERT_NE(cube, nullptr);
	IDirect3DSurface8 *face = nullptr;
	ASSERT_EQ(cube->GetCubeMapSurface(D3DCUBEMAP_FACE_NEGATIVE_Z, 0, &face), D3D_OK);
	IDirect3DCubeTexture8 *cubeContainer = nullptr;
	ASSERT_EQ(face->GetContainer(TestCubeTexture8Guid, reinterpret_cast<void **>(&cubeContainer)), D3D_OK);
	EXPECT_EQ(cubeContainer, cube);
	cubeContainer->Release();
	face->Release();
	cube->Release();

	IDirect3DVolumeTexture8 *vol = NativeD3D8::Create_Volume_Texture(4, 4, 4, 1, 0, D3DFMT_X8R8G8B8, D3DPOOL_MANAGED);
	ASSERT_NE(vol, nullptr);
	D3DLOCKED_BOX box{};
	ASSERT_EQ(vol->LockBox(0, &box, nullptr, 0), D3D_OK);
	EXPECT_EQ(box.RowPitch, 16);
	EXPECT_EQ(box.SlicePitch, 64);
	ASSERT_EQ(vol->UnlockBox(0), D3D_OK);
	vol->Release();

	IDirect3DVertexBuffer8 *vb = NativeD3D8::Create_Vertex_Buffer(64, D3DUSAGE_WRITEONLY, D3DFVF_XYZ, D3DPOOL_MANAGED);
	ASSERT_NE(vb, nullptr);
	BYTE *vbPtr = nullptr;
	ASSERT_EQ(vb->Lock(16, 16, &vbPtr, 0), D3D_OK);
	std::memset(vbPtr, 0x5a, 16);
	ASSERT_EQ(vb->Unlock(), D3D_OK);
	ASSERT_EQ(vb->Lock(0, 0, &vbPtr, D3DLOCK_READONLY), D3D_OK);
	EXPECT_EQ(vbPtr[15], 0u);
	EXPECT_EQ(vbPtr[16], 0x5au);
	EXPECT_EQ(vbPtr[31], 0x5au);
	ASSERT_EQ(vb->Unlock(), D3D_OK);
	vb->Release();

	IDirect3DIndexBuffer8 *ib = NativeD3D8::Create_Index_Buffer(12, D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_MANAGED);
	ASSERT_NE(ib, nullptr);
	D3DINDEXBUFFER_DESC ibDesc{};
	ASSERT_EQ(ib->GetDesc(&ibDesc), D3D_OK);
	EXPECT_EQ(ibDesc.Size, 12u);
	EXPECT_EQ(ibDesc.Format, D3DFMT_INDEX16);
	ib->Release();
}

}
