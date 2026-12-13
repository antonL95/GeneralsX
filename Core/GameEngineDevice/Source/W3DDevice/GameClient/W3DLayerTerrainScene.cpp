#include "W3DDevice/GameClient/W3DLayerTerrainScene.h"

#include "Common/GlobalData.h"
#include "Common/MapObject.h"
#include "GameClient/Shadow.h"
#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "W3DDevice/GameClient/RetailEffectInput.h"
#include "W3DDevice/GameClient/W3DLayerFrame.h"
#include "W3DDevice/GameClient/RetailTerrainShadow.h"
#include "W3DDevice/GameClient/W3DLayerBuffers.h"
#include "W3DDevice/GameClient/W3DLayerTextures.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "W3DDevice/GameClient/W3DShroud.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"
#include "WW3D2/camera.h"
#include "WW3D2/dx8fvf.h"
#include "WW3D2/dx8indexbuffer.h"
#include "WW3D2/dx8vertexbuffer.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/scene.h"
#include "WW3D2/shader.h"
#include "WW3D2/texture.h"
#include "WW3D2/textureloader.h"
#include "WWMath/matrix3d.h"
#include "WWMath/matrix4.h"

#undef interface
#include "W3DDevice/GameClient/RetailShadowLayerSpec.h"
#include "W3DDevice/GameClient/W3DLayerTerrainDraw.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_set>
#include <vector>

namespace
{
bool Layer_Test_Logging_Enabled()
{
	static const bool enabled = std::getenv("GENERALSX_TEST_RENDER_TIME") != nullptr ||
		std::getenv("GENERALSX_TEST_COMMANDS") != nullptr ||
		std::getenv("GENERALSX_LAYER_TEST_LOG") != nullptr;
	return enabled;
}
}

static_assert(sizeof(W3DLayerTerrainVertex) == sizeof(RetailFX::TerrainVertex));
static_assert(offsetof(W3DLayerTerrainVertex, position) == offsetof(RetailFX::TerrainVertex, position));
static_assert(offsetof(W3DLayerTerrainVertex, normal) == offsetof(RetailFX::TerrainVertex, normal));
static_assert(offsetof(W3DLayerTerrainVertex, diffuse) == offsetof(RetailFX::TerrainVertex, diffuse));
static_assert(offsetof(W3DLayerTerrainVertex, uv) == offsetof(RetailFX::TerrainVertex, uv));
static_assert(offsetof(W3DLayerTerrainVertex, fill) == offsetof(RetailFX::TerrainVertex, fill));

static_assert(sizeof(W3DLayerVegetationVertex) == sizeof(RetailFX::VegetationVertex));
static_assert(offsetof(W3DLayerVegetationVertex, position) == offsetof(RetailFX::VegetationVertex, position));
static_assert(offsetof(W3DLayerVegetationVertex, normal) == offsetof(RetailFX::VegetationVertex, normal));
static_assert(offsetof(W3DLayerVegetationVertex, uv) == offsetof(RetailFX::VegetationVertex, uv));
static_assert(offsetof(W3DLayerVegetationVertex, sway) == offsetof(RetailFX::VegetationVertex, sway));
static_assert(offsetof(W3DLayerVegetationVertex, color) == offsetof(RetailFX::VegetationVertex, color));

struct W3DLayerTerrainScene::Scratch
{
	struct DecalStream
	{
		std::size_t first = 0;
		std::vector<std::byte> bytes;

		void Write(std::size_t offset, std::span<const std::byte> source)
		{
			if (offset == 0 || offset < first || offset - first > bytes.size())
			{
				first = offset;
				bytes.clear();
			}
			const std::size_t local = offset - first;
			bytes.resize(local + source.size());
			std::copy(source.begin(), source.end(), bytes.begin() + local);
		}

		std::span<const std::byte> Read(std::size_t offset, std::size_t size) const
		{
			if (offset < first)
				return {};
			const std::size_t local = offset - first;
			if (local > bytes.size() || size > bytes.size() - local)
				return {};
			return std::span<const std::byte>(bytes).subspan(local, size);
		}
	};

	std::vector<W3DLayerTerrainBlockDraw> blocks;
	std::vector<Render::BufferId> shadowTiles;
	std::vector<W3DLayerTerrainVertex> thirdVertices;
	std::vector<W3DLayerVegetationVertex> vegetationVertices;
	DecalStream decalVertices;
	DecalStream decalIndices;
};

namespace
{

std::atomic<W3DLayerTerrainScene *> ActiveTerrainScene{nullptr};

void Fill_Identity(float (&out)[4][4])
{
	std::memset(out, 0, sizeof(out));
	out[0][0] = 1.0f;
	out[1][1] = 1.0f;
	out[2][2] = 1.0f;
	out[3][3] = 1.0f;
}

void Copy_Matrix4_ColMajor(const Matrix4x4 &in, float (&out)[4][4])
{
	for (unsigned r = 0; r < 4; ++r)
		for (unsigned c = 0; c < 4; ++c)
			out[r][c] = in[r][c];
}

void Copy_Matrix3D_RowMajor(const Matrix3D &in, float (&out)[4][4])
{
	const Matrix4x4 transposed = Matrix4x4(in).Transpose();
	for (unsigned r = 0; r < 4; ++r)
		for (unsigned c = 0; c < 4; ++c)
			out[r][c] = transposed[r][c];
}

void Multiply_4x4_RowMajor(const float (&a)[4][4], const float (&b)[4][4], float (&out)[4][4])
{
	float result[4][4] = {};
	for (unsigned r = 0; r < 4; ++r)
		for (unsigned c = 0; c < 4; ++c)
			result[r][c] = a[r][0] * b[0][c] + a[r][1] * b[1][c] + a[r][2] * b[2][c] + a[r][3] * b[3][c];
	std::memcpy(out, result, sizeof(out));
}

Render::CullMode Cull_From_Shader(const ShaderClass &shader)
{
	if (shader.Get_Cull_Mode() == ShaderClass::CULL_MODE_DISABLE)
		return Render::CullMode::None;
	return ShaderClass::Is_Backface_Culling_Inverted()
		? Render::CullMode::Back
		: Render::CullMode::Front;
}

std::uint32_t Pack_Fog_Color(const Vector3 &color)
{
	const auto channel = [](float value) -> std::uint32_t {
		return static_cast<std::uint32_t>(std::clamp(value, 0.0f, 1.0f) * 255.0f);
	};
	return (channel(color.X) << 16) | (channel(color.Y) << 8) | channel(color.Z);
}

}

W3DLayerTerrainScene::ScopedCamera::ScopedCamera(W3DLayerTerrainScene *scene, CameraClass *camera)
	: Scene(scene && camera ? scene : nullptr)
{
	if (!Scene)
		return;
	Previous = Scene->ActiveCamera;
	CameraState next;
	if (Scene->Build_Camera_State(*camera, next))
		Scene->Apply_Camera_State(next);
}

W3DLayerTerrainScene::ScopedCamera::~ScopedCamera()
{
	if (Scene)
		Scene->Apply_Camera_State(Previous);
}

W3DLayerTerrainScene::W3DLayerTerrainScene(Render::Device &device, W3DLayerBuffers &buffers, W3DLayerTextures &textures,
	const W3DLayerRenderCache &cache)
	: Layer(device), Buffers(buffers), Textures(textures),
	  Draw(std::make_unique<W3DLayerTerrainDraw>(device, cache)), ScratchData(std::make_unique<Scratch>())
{
}

W3DLayerTerrainScene::~W3DLayerTerrainScene()
{
	W3DLayerTerrainScene *expected = this;
	ActiveTerrainScene.compare_exchange_strong(expected, nullptr);
}

const W3DLayerTerrainCounts &W3DLayerTerrainScene::Counts() const
{
	return Draw->Counts();
}

W3DLayerTerrainScene *W3DLayerTerrainScene::Active()
{
	return DX8Wrapper::Observer_Thread() ? ActiveTerrainScene.load() : nullptr;
}

std::array<RetailFX::Register, 4> W3DLayerTerrainScene::Fog_From_Scene(SceneClass *scene)
{
	if (!scene)
		return RetailFX::fogBindings(0u, 0u, std::bit_cast<std::uint32_t>(0.0f), std::bit_cast<std::uint32_t>(1.0f));
	float start = 0.0f;
	float end = 1.0f;
	scene->Get_Fog_Range(&start, &end);
	return RetailFX::fogBindings(scene->Get_Fog_Enable() ? 1u : 0u, Pack_Fog_Color(scene->Get_Fog_Color()),
		std::bit_cast<std::uint32_t>(start), std::bit_cast<std::uint32_t>(end));
}

void W3DLayerTerrainScene::Camera_Effect_Matrices(CameraClass &camera, float (&world)[4][4], float (&view)[4][4],
	float (&inverseView)[4][4], float (&projection)[4][4], float (&viewProjection)[4][4])
{
	Fill_Identity(world);
	Matrix3D viewMatrix;
	camera.Get_View_Matrix(&viewMatrix);
	Copy_Matrix3D_RowMajor(viewMatrix, view);
	Copy_Matrix3D_RowMajor(camera.Get_Transform(), inverseView);
	Matrix4x4 d3dProjection;
	camera.Get_D3D_Projection_Matrix(&d3dProjection);
	float colMajor[4][4] = {};
	Copy_Matrix4_ColMajor(d3dProjection, colMajor);
	float zNear = 0.0f;
	float zFar = 0.0f;
	camera.Get_Clip_Planes(zNear, zFar);
	Transpose_D3D_Projection(colMajor, zNear, zFar, 0, projection);
	Multiply_4x4_RowMajor(view, projection, viewProjection);
}

void W3DLayerTerrainScene::Write_Matrix_Registers(std::span<RetailFX::Register> values, const float (&matrix)[4][4])
{
	for (unsigned i = 0; i < values.size() && i < 4; ++i)
		values[i] = {matrix[0][i], matrix[1][i], matrix[2][i], matrix[3][i]};
}

bool W3DLayerTerrainScene::Build_Camera_State(CameraClass &camera, CameraState &out) const
{
	out = {};
	const ViewportClass &vp = camera.Get_Viewport();
	float minDepth = 0.0f;
	float maxDepth = 1.0f;
	camera.Get_Depth_Range(&minDepth, &maxDepth);
	W3DLayerTerrainViewportInput vpInput;
	vpInput.minX = vp.Min.X;
	vpInput.minY = vp.Min.Y;
	vpInput.maxX = vp.Max.X;
	vpInput.maxY = vp.Max.Y;
	vpInput.targetWidth = SceneWidth;
	vpInput.targetHeight = SceneHeight;
	vpInput.minDepth = minDepth;
	vpInput.maxDepth = maxDepth;
	if (!Compute_Terrain_Viewport(vpInput, out.viewport, out.scissor))
		return false;

	Matrix3D viewMatrix;
	camera.Get_View_Matrix(&viewMatrix);
	Copy_Matrix3D_RowMajor(viewMatrix, out.view);
	Copy_Matrix3D_RowMajor(camera.Get_Transform(), out.inverseView);

	Matrix4x4 d3dProjection;
	camera.Get_D3D_Projection_Matrix(&d3dProjection);
	float colMajor[4][4] = {};
	Copy_Matrix4_ColMajor(d3dProjection, colMajor);
	float zNear = 0.0f;
	float zFar = 0.0f;
	camera.Get_Clip_Planes(zNear, zFar);
	Transpose_D3D_Projection(colMajor, zNear, zFar, 0, out.projection);
	out.valid = true;
	return true;
}

void W3DLayerTerrainScene::Apply_Camera_State(const CameraState &state)
{
	ActiveCamera = state;
	if (ActiveCamera.valid)
		Draw->Set_Viewport(ActiveCamera.viewport, ActiveCamera.scissor);
}

void W3DLayerTerrainScene::Begin(const Render::TargetFormats &formats, int width, int height, unsigned frame)
{
	SceneWidth = width;
	SceneHeight = height;
	Frame = frame;
	ActiveCamera = {};
	ScratchData->decalVertices.bytes.clear();
	ScratchData->decalIndices.bytes.clear();
	Draw->Reset_Counts();
	Refusals.clear();
	const Render::Viewport viewport{0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height), 0.0f, 1.0f};
	const Render::ScissorRect scissor{0, 0, static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)};
	Draw->Begin(formats, viewport, scissor);
	SceneActive = true;
	ActiveTerrainScene.store(this);
}

void W3DLayerTerrainScene::End(unsigned frame, bool reflection)
{
	W3DLayerTerrainScene *expected = this;
	ActiveTerrainScene.compare_exchange_strong(expected, nullptr);
	SceneActive = false;
	ActiveCamera = {};
	Draw->End();
	if (Layer_Test_Logging_Enabled())
	{
		const auto &counts = Draw->Counts();
		const char *scope = reflection ? "reflection" : "layer";
		std::fprintf(stderr,
			"TEST %s-terrain-draws frame=%u depth=%llu base=%llu blend=%llu third=%llu trees=%llu shroud=%llu shore=%llu "
			"roads=%llu blend3=%llu scorch=%llu tracks=%llu shadow=%llu decal_alpha=%llu decal_additive=%llu decal_multiplicative=%llu\n",
			scope, frame,
			static_cast<unsigned long long>(counts.terrainDepthDraws),
			static_cast<unsigned long long>(counts.terrainBaseDraws),
			static_cast<unsigned long long>(counts.terrainBlendDraws),
			static_cast<unsigned long long>(counts.terrainThirdDraws),
			static_cast<unsigned long long>(counts.vegetationDraws),
			static_cast<unsigned long long>(counts.shroudDraws),
			static_cast<unsigned long long>(counts.shoreDraws),
			static_cast<unsigned long long>(counts.roadDraws),
			static_cast<unsigned long long>(counts.blend3Draws),
			static_cast<unsigned long long>(counts.scorchDraws),
			static_cast<unsigned long long>(counts.trackDraws),
			static_cast<unsigned long long>(counts.terrainShadowDraws),
			static_cast<unsigned long long>(counts.projectedDecalDraws[static_cast<std::size_t>(RetailShadowLayer::DecalBlend::Alpha)]),
			static_cast<unsigned long long>(counts.projectedDecalDraws[static_cast<std::size_t>(RetailShadowLayer::DecalBlend::Additive)]),
			static_cast<unsigned long long>(counts.projectedDecalDraws[static_cast<std::size_t>(RetailShadowLayer::DecalBlend::Multiplicative)]));
		for (const auto &[reason, count] : Refusals)
			std::fprintf(stderr, "TEST %s-terrain-refusals frame=%u reason=%s count=%u\n", scope, frame, reason.c_str(), count);
	}
	Refusals.clear();
}

void W3DLayerTerrainScene::Ensure_Effects_Loaded()
{
	if (!TerrainEffectAttempted)
	{
		TerrainEffectAttempted = true;
		if (const auto effect = RetailFX::loadEffectFile("shaders/compiled/terrain.fxo"))
		{
			std::string error;
			if (!Draw->Configure_Terrain_Effect(*effect, &error) && !error.empty())
				std::fprintf(stderr, "TEST layer-terrain-effect-error effect=terrain detail=%s\n", error.c_str());
		}
	}
	if (!VegetationEffectAttempted)
	{
		VegetationEffectAttempted = true;
		if (const auto effect = RetailFX::loadEffectFile("shaders/compiled/vegetation.fxo"))
		{
			std::string error;
			if (!Draw->Configure_Vegetation_Effect(*effect, &error) && !error.empty())
				std::fprintf(stderr, "TEST layer-terrain-effect-error effect=vegetation detail=%s\n", error.c_str());
		}
	}
}

void W3DLayerTerrainScene::Prewarm_Decals(const Render::TargetFormats &formats)
{
	if (Draw)
		Draw->Prewarm_Decals(formats);
}

void W3DLayerTerrainScene::Prewarm_Map(BaseHeightMapRenderObjClass &terrain, unsigned frame)
{
	if (MapPrewarmed)
		return;
	MapPrewarmed = true;
	Frame = frame;
	Layer.Flush_Uploads();
	Ensure_Effects_Loaded();

	unsigned texturesBound = 0;
	unsigned buffersBound = 0;
	std::unordered_set<TextureClass *> seenTextures;
	std::unordered_set<const void *> seenBuffers;

	terrain.forEachLayerTerrainTexture([&](TextureClass *texture) {
		if (!texture || !seenTextures.insert(texture).second)
			return;
		if (Bind_Texture(texture))
			++texturesBound;
	});

	terrain.forEachLayerTerrainBuffer([&](DX8VertexBufferClass *vb, DX8IndexBufferClass *ib) {
		if (vb)
		{
			if (auto *resource = vb->Get_DX8_Vertex_Buffer(); resource && seenBuffers.insert(resource).second)
			{
				if (Buffers.Bind(resource))
					++buffersBound;
			}
		}
		if (ib)
		{
			if (auto *resource = ib->Get_DX8_Index_Buffer(); resource && seenBuffers.insert(resource).second)
			{
				if (Buffers.Bind(resource))
					++buffersBound;
			}
		}
	});

	const unsigned effectsReady = static_cast<unsigned>(Draw->Terrain_Effect_Ready(false)) +
		static_cast<unsigned>(Draw->Terrain_Effect_Ready(true)) +
		static_cast<unsigned>(Draw->Vegetation_Effect_Ready());
	const std::uint64_t uploadsSubmitted = Layer.Flush_Uploads();
	if (Layer_Test_Logging_Enabled())
		std::fprintf(stderr,
			"TEST layer-terrain-prewarm frame=%u textures=%u buffers=%u effects=%u uploads=%llu\n",
			frame, texturesBound, buffersBound, effectsReady, static_cast<unsigned long long>(uploadsSubmitted));
}

void W3DLayerTerrainScene::Reset_Map()
{
	MapPrewarmed = false;
	Refusals.clear();
}

void W3DLayerTerrainScene::Refuse(const char *reason, const std::string &detail)
{
	auto &count = Refusals[reason];
	if (count++ == 0 && !detail.empty())
		std::fprintf(stderr, "TEST %s-terrain-refusal-detail reason=%s detail=%s\n",
			W3DLayerFrame::Is_Drawing_Reflection_World() ? "reflection" : "layer", reason, detail.c_str());
}

Render::TextureId W3DLayerTerrainScene::Bind_Texture(TextureClass *texture)
{
	if (!texture)
		return {};
	if (!texture->Is_Initialized())
		TextureLoader::Request_Foreground_Loading(texture);
	if (texture->Is_Missing_Texture())
		return {};
	auto *source = texture->Peek_D3D_Base_Texture();
	if (!source)
		return {};
	if (const Render::TextureId existing = Textures.Bind(source))
		return existing;
	Textures.Texture_Created(source);
	Textures.Texture_Named(source, texture->Get_Texture_Name().str());
	return Textures.Bind(source);
}

bool W3DLayerTerrainScene::Read_Static_Geometry(DX8VertexBufferClass *vb, DX8IndexBufferClass *ib, ResolvedGeometry &out)
{
	if (!vb || !ib)
		return false;
	out = {};
	out.fvf = vb->FVF_Info().Get_FVF();
	out.vertexBuffer = Buffers.Bind(vb->Get_DX8_Vertex_Buffer());
	out.indexBuffer = Buffers.Bind(ib->Get_DX8_Index_Buffer());
	return static_cast<bool>(out.vertexBuffer) && static_cast<bool>(out.indexBuffer);
}

bool W3DLayerTerrainScene::Submit_Depth_Prepass(DX8VertexBufferClass *vb, DX8IndexBufferClass *ib, unsigned indexCount,
	const ShaderClass &shader)
{
	if (!SceneActive || indexCount == 0)
		return false;
	if (!ActiveCamera.valid)
	{
		Refuse("terrain-depth-camera");
		return false;
	}
	ResolvedGeometry geometry;
	if (!Read_Static_Geometry(vb, ib, geometry))
	{
		Refuse("terrain-depth-geometry");
		return false;
	}
	W3DLayerTerrainDepthCall call;
	call.fvf = geometry.fvf;
	call.vertexBuffer = geometry.vertexBuffer;
	call.vertexOffset = geometry.vertexOffset;
	call.indexBuffer = geometry.indexBuffer;
	call.indexOffset = geometry.indexOffset;
	call.indexCount = indexCount;
	call.firstIndex = geometry.firstIndex;
	call.baseVertex = geometry.baseVertex;
	Fill_Identity(call.world);
	std::memcpy(call.view, ActiveCamera.view, sizeof(call.view));
	std::memcpy(call.projection, ActiveCamera.projection, sizeof(call.projection));
	call.cull = Cull_From_Shader(shader);
	std::string error;
	if (!Draw->Draw_Depth_Prepass(call, &error))
	{
		Refuse("terrain-depth-draw", error);
		return false;
	}
	return true;
}

bool W3DLayerTerrainScene::Submit_Shadow_Receiver(std::span<DX8VertexBufferClass *const> tiles, DX8IndexBufferClass *ib,
	unsigned indexCount, const RetailTerrainShadow &shadow, const ShaderClass &shader)
{
	if (!SceneActive || tiles.empty() || !ib || indexCount == 0)
		return false;
	W3DTerrainShadowReceiver receiver;
	if (!shadow.getLayerReceiver(receiver))
		return false;
	if (!ActiveCamera.valid)
	{
		Refuse("terrain-shadow-camera");
		return false;
	}
	const auto texture = Textures.Find_External(receiver.texture);
	if (!texture)
	{
		Refuse("terrain-shadow-texture");
		return false;
	}
	const auto indices = Buffers.Bind(ib->Get_DX8_Index_Buffer());
	if (!indices)
	{
		Refuse("terrain-shadow-indices");
		return false;
	}
	auto &vertices = ScratchData->shadowTiles;
	vertices.clear();
	vertices.reserve(tiles.size());
	for (auto *tile : tiles)
	{
		if (!tile || tile->FVF_Info().Get_FVF() != RetailShadowLayer::TerrainShadowReceiveFvf)
		{
			Refuse("terrain-shadow-layout");
			return false;
		}
		const auto held = Buffers.Bind(tile->Get_DX8_Vertex_Buffer());
		if (!held)
		{
			Refuse("terrain-shadow-vertices");
			return false;
		}
		vertices.push_back(held);
	}
	float world[4][4];
	Fill_Identity(world);
	W3DLayerTerrainShadowCall call{vertices, indices, texture, indexCount, Cull_From_Shader(shader),
		RetailShadowLayer::Build_Terrain_Shadow_Receive_Vertex_Constants(world, ActiveCamera.view,
			ActiveCamera.projection, ActiveCamera.inverseView, receiver.worldToShadow, receiver.mapSize),
		RetailShadowLayer::Build_Terrain_Shadow_Receive_Pixel_Constants(receiver.viewDistance,
			receiver.fillRed, receiver.fillGreen, receiver.fillBlue, receiver.mapSize)};
	std::string error;
	if (!Draw->Draw_Shadow_Receiver(call, &error))
	{
		Refuse("terrain-shadow-receiver", error);
		return false;
	}
	return true;
}

bool W3DLayerTerrainScene::Submit_Retail_Terrain(bool shadowPass, std::uint64_t quadIndexSerial,
	std::span<const W3DLayerRetailTerrainBlockSerials> blocks,
	std::span<const RetailFX::TerrainVertex> thirdVertices,
	std::span<const std::uint32_t> thirdIndices,
	const RetailFX::SetBinding &setBinding,
	const W3DLayerRetailTerrainTextures &textures)
{
	if (!SceneActive || blocks.empty())
		return false;
	Ensure_Effects_Loaded();
	if (!Draw->Terrain_Effect_Ready(shadowPass))
	{
		Refuse(shadowPass ? "terrain-shadow-effect" : "terrain-plain-effect");
		return false;
	}
	if (!ActiveCamera.valid)
	{
		Refuse("terrain-retail-camera");
		return false;
	}
	const Render::BufferId quadIndices = Buffers.Find_Held_Index(quadIndexSerial);
	if (!quadIndices)
	{
		Refuse("terrain-held-indices");
		return false;
	}
	auto &blockScratch = ScratchData->blocks;
	blockScratch.clear();
	blockScratch.reserve(blocks.size());
	for (const auto &block : blocks)
	{
		W3DLayerTerrainBlockDraw item;
		if (block.baseIndexCount > 0)
		{
			item.baseVertices = Buffers.Find_Held_Vertex(block.baseSerial);
			item.baseIndexCount = block.baseIndexCount;
			if (!item.baseVertices)
			{
				Refuse("terrain-held-vertices");
				return false;
			}
		}
		if (block.blendIndexCount > 0)
		{
			item.blendVertices = Buffers.Find_Held_Vertex(block.blendSerial);
			item.blendIndexCount = block.blendIndexCount;
			if (!item.blendVertices)
			{
				Refuse("terrain-held-vertices");
				return false;
			}
		}
		if (item.baseIndexCount > 0 || item.blendIndexCount > 0)
			blockScratch.push_back(item);
	}
	if (blockScratch.empty())
		return false;

	const Render::TextureId baseId = Bind_Texture(textures.base);
	const Render::TextureId cloudId = Bind_Texture(textures.cloud);
	const Render::TextureId macroId = Bind_Texture(textures.macro);
	Render::TextureId thirdAtlasId;
	if (!thirdIndices.empty())
		thirdAtlasId = Bind_Texture(textures.thirdAtlas);
	Render::TextureId shadowMapId;
	if (shadowPass)
	{
		shadowMapId = Textures.Find_External(textures.shadowMap);
		if (!shadowMapId)
		{
			Refuse("terrain-shadow-texture");
			return false;
		}
	}
	if (!baseId || !macroId)
	{
		Refuse("terrain-retail-texture");
		return false;
	}

	auto &thirdVertexScratch = ScratchData->thirdVertices;
	thirdVertexScratch.resize(thirdVertices.size());
	if (!thirdVertices.empty())
		std::memcpy(thirdVertexScratch.data(), thirdVertices.data(), thirdVertices.size_bytes());

	W3DLayerRetailTerrainCall call;
	call.shadowPass = shadowPass;
	call.quadIndices = quadIndices;
	call.blocks = blockScratch;
	call.thirdVertices = thirdVertexScratch;
	call.thirdIndices = thirdIndices;
	call.thirdAtlas = thirdAtlasId;
	call.setBinding = setBinding;
	call.getTexture = [&](std::string_view name) -> Render::TextureId {
		if (name == "BaseTexture")
			return baseId;
		if (name == "CloudTexture")
			return cloudId;
		if (name == "MacroTexture")
			return macroId;
		if (name == "ShadowMap")
			return shadowMapId;
		return {};
	};
	std::string error;
	if (!Draw->Draw_Retail_Terrain(call, &error))
	{
		Refuse(shadowPass ? "terrain-shadow-draw" : "terrain-retail-draw", error);
		return false;
	}
	return true;
}

bool W3DLayerTerrainScene::Submit_Retail_Vegetation(std::span<const RetailFX::VegetationVertex> vertices,
	std::span<const std::uint16_t> indices,
	const RetailFX::SetBinding &setBinding,
	const W3DLayerRetailVegetationTextures &textures,
	int batch,
	std::uint64_t geometryRevision,
	std::uint32_t dirtyVertexBegin,
	std::uint32_t dirtyVertexEnd)
{
	if (!SceneActive || vertices.empty() || indices.empty())
		return false;
	Ensure_Effects_Loaded();
	if (!Draw->Vegetation_Effect_Ready())
	{
		Refuse("terrain-vegetation-effect");
		return false;
	}
	if (!ActiveCamera.valid)
	{
		Refuse("terrain-vegetation-camera");
		return false;
	}
	const Render::TextureId baseId = Bind_Texture(textures.base);
	const Render::TextureId shroudId = Bind_Texture(textures.shroud);
	const Render::TextureId cloudId = Bind_Texture(textures.cloud);
	if (!baseId)
	{
		Refuse("terrain-vegetation-texture");
		return false;
	}

	W3DLayerVegetationCall call;
	call.indexCount = static_cast<std::uint32_t>(indices.size());
	call.batch = batch;
	call.geometryRevision = geometryRevision;
	call.dirtyVertexBegin = dirtyVertexBegin;
	call.dirtyVertexEnd = dirtyVertexEnd;
	const auto vbBytes = static_cast<std::uint32_t>(vertices.size_bytes());
	const auto ibBytes = static_cast<std::uint32_t>(indices.size_bytes());
	if (!Draw->Vegetation_Batch_Current(batch, geometryRevision, vbBytes, ibBytes))
	{
		auto &vegetationScratch = ScratchData->vegetationVertices;
		vegetationScratch.resize(vertices.size());
		std::memcpy(vegetationScratch.data(), vertices.data(), vertices.size_bytes());
		call.vertices = vegetationScratch;
		call.indices = indices;
	}
	call.setBinding = setBinding;
	const auto &snapshot = DX8Wrapper::State_Snapshots().Block(DX8Wrapper::Current_State_Snapshot());
	for (std::size_t slot = 0; slot < call.samplerMaxAnisotropy.size(); ++slot)
		call.samplerMaxAnisotropy[slot] = snapshot.Value(Render::Stage_State_Slot(slot, D3DTSS_MAXANISOTROPY)).value_or(1u);
	call.getTexture = [&](std::string_view name) -> Render::TextureId {
		if (name == "BaseTexture")
			return baseId;
		if (name == "ShroudTexture")
			return shroudId;
		if (name == "CloudTexture")
			return cloudId;
		return {};
	};
	std::string error;
	if (!Draw->Draw_Retail_Vegetation(call, &error))
	{
		Refuse("terrain-vegetation-draw", error);
		return false;
	}
	return true;
}

bool W3DLayerTerrainScene::Submit_Shroud(DX8VertexBufferClass *vb, DX8IndexBufferClass *ib, unsigned indexCount,
	W3DShroud *shroud, const WorldHeightMap *map, bool alphaFogOfWar, const ShaderClass &shader)
{
	if (!SceneActive || indexCount == 0 || !shroud)
		return false;
	if (!ActiveCamera.valid)
	{
		Refuse("terrain-shroud-camera");
		return false;
	}
	ResolvedGeometry geometry;
	if (!Read_Static_Geometry(vb, ib, geometry))
	{
		Refuse("terrain-shroud-geometry");
		return false;
	}
	TextureClass *shroudTexture = shroud->getShroudTexture();
	const Render::TextureId textureId = Bind_Texture(shroudTexture);
	if (!textureId)
	{
		Refuse("terrain-shroud-texture");
		return false;
	}
	W3DLayerShroudProjectionInput projInput;
	projInput.cellWidth = shroud->getCellWidth();
	projInput.cellHeight = shroud->getCellHeight();
	projInput.drawOriginX = shroud->getDrawOriginX();
	projInput.drawOriginY = shroud->getDrawOriginY();
	projInput.textureWidth = shroud->getTextureWidth();
	projInput.textureHeight = shroud->getTextureHeight();
	projInput.hasMap = map != nullptr;

	W3DLayerTerrainShroudCall call;
	call.fvf = geometry.fvf;
	call.vertexBuffer = geometry.vertexBuffer;
	call.vertexOffset = geometry.vertexOffset;
	call.indexBuffer = geometry.indexBuffer;
	call.indexOffset = geometry.indexOffset;
	call.indexCount = indexCount;
	call.firstIndex = geometry.firstIndex;
	call.baseVertex = geometry.baseVertex;
	Fill_Identity(call.world);
	std::memcpy(call.view, ActiveCamera.view, sizeof(call.view));
	std::memcpy(call.projection, ActiveCamera.projection, sizeof(call.projection));
	if (!Compute_Shroud_Projection_Matrix(ActiveCamera.inverseView, projInput, call.shroudProjection))
	{
		Refuse("terrain-shroud-projection");
		return false;
	}
	call.shroudTexture = textureId;
	call.filterLinear = shroudTexture->Get_Filter().Get_Min_Filter() != TextureFilterClass::FILTER_TYPE_NONE;
	call.alphaFogOfWar = alphaFogOfWar;
	call.cull = Cull_From_Shader(shader);
	std::string error;
	if (!Draw->Draw_Shroud_Pass(call, &error))
	{
		Refuse("terrain-shroud-draw", error);
		return false;
	}
	return true;
}

bool W3DLayerTerrainScene::Submit_Shore(const VertexFormatXYZNDUV2 *vertices, unsigned vertexCount,
	const std::uint16_t *indices, unsigned indexCount, TextureClass *destAlphaTexture,
	const ShaderClass &shader)
{
	if (!SceneActive || !vertices || vertexCount == 0 || !indices || indexCount == 0)
		return false;
	if (!ActiveCamera.valid)
	{
		Refuse("terrain-shore-camera");
		return false;
	}
	const Render::TextureId lutId = Bind_Texture(destAlphaTexture);
	if (!lutId)
	{
		Refuse("terrain-shore-texture");
		return false;
	}
	const auto vbBytes = static_cast<std::uint32_t>(vertexCount * sizeof(VertexFormatXYZNDUV2));
	const auto ibBytes = static_cast<std::uint32_t>(indexCount * sizeof(std::uint16_t));
	const Render::TransientAllocation vb = Layer.Allocate_Transient(Render::BufferUsage::Vertex, vbBytes);
	const Render::TransientAllocation ib = Layer.Allocate_Transient(Render::BufferUsage::Index, ibBytes);
	if (!vb || !ib)
	{
		Refuse("terrain-shore-staging");
		return false;
	}
	std::memcpy(vb.cpu, vertices, vbBytes);
	std::memcpy(ib.cpu, indices, ibBytes);

	W3DLayerTerrainShoreCall call;
	call.fvf = DX8_FVF_XYZNDUV2;
	call.vertexBuffer = vb.buffer;
	call.vertexOffset = vb.offset;
	call.indexBuffer = ib.buffer;
	call.indexOffset = ib.offset;
	call.indexCount = indexCount;
	call.firstIndex = 0;
	call.baseVertex = 0;
	Fill_Identity(call.world);
	std::memcpy(call.view, ActiveCamera.view, sizeof(call.view));
	std::memcpy(call.projection, ActiveCamera.projection, sizeof(call.projection));
	call.destAlphaLut = lutId;
	call.cull = Cull_From_Shader(shader);
	std::string error;
	if (!Draw->Draw_Shore_Pass(call, &error))
	{
		Refuse("terrain-shore-draw", error);
		return false;
	}
	return true;
}

bool W3DLayerTerrainScene::Submit_Road_Call(bool isBlend3, bool clampBase, const ResolvedGeometry &geometry,
	unsigned indexCount, TextureClass *baseTexture, TextureClass *noise1Texture, TextureClass *noise2Texture,
	const WorldHeightMap *map, const ShaderClass &shader)
{
	const Render::TextureId baseId = Bind_Texture(baseTexture);
	if (!baseId)
	{
		Refuse(isBlend3 ? "terrain-blend3-texture" : "terrain-road-texture");
		return false;
	}

	W3DLayerTerrainRoadCall call;
	call.fvf = geometry.fvf;
	call.vertexBuffer = geometry.vertexBuffer;
	call.vertexOffset = geometry.vertexOffset;
	call.indexBuffer = geometry.indexBuffer;
	call.indexOffset = geometry.indexOffset;
	call.indexCount = indexCount;
	call.firstIndex = geometry.firstIndex;
	call.baseVertex = geometry.baseVertex;
	Fill_Identity(call.world);
	std::memcpy(call.view, ActiveCamera.view, sizeof(call.view));
	std::memcpy(call.projection, ActiveCamera.projection, sizeof(call.projection));
	call.baseTexture = baseId;
	call.isBlend3 = isBlend3;
	call.clampBase = clampBase;
	call.cull = Cull_From_Shader(shader);

	const Render::TextureId noise1Id = noise1Texture ? Bind_Texture(noise1Texture) : Render::TextureId{};
	const Render::TextureId noise2Id = noise2Texture ? Bind_Texture(noise2Texture) : Render::TextureId{};

	float noise1Matrix[4][4] = {};
	float noise2Matrix[4][4] = {};
	if (noise1Id)
		Compute_Noise1_Projection_Matrix(ActiveCamera.inverseView, W3DShaderManager::getRetailCloudUV(), noise1Matrix);
	if (noise2Id)
	{
		W3DLayerNoise2ProjectionInput noise2Input;
		noise2Input.mapXYFactor = MAP_XY_FACTOR;
		if (map)
		{
			noise2Input.macroStretched = map->isRetailMacroStretched();
			noise2Input.hasRetailEnvironment = map->hasRetailEnvironment();
			noise2Input.xExtent = map->getXExtent();
			noise2Input.yExtent = map->getYExtent();
			noise2Input.borderSize = map->getBorderSizeInline();
		}
		Compute_Noise2_Projection_Matrix(ActiveCamera.inverseView, noise2Input, noise2Matrix);
	}

	if (noise1Id)
	{
		call.noise1Texture = noise1Id;
		std::memcpy(call.noise1Matrix, noise1Matrix, sizeof(call.noise1Matrix));
		if (noise2Id)
		{
			call.noise2Texture = noise2Id;
			std::memcpy(call.noise2Matrix, noise2Matrix, sizeof(call.noise2Matrix));
		}
	}
	else if (noise2Id)
	{
		call.noise1Texture = noise2Id;
		std::memcpy(call.noise1Matrix, noise2Matrix, sizeof(call.noise1Matrix));
	}

	std::string error;
	if (!Draw->Draw_Road_Or_Blend3_Pass(call, &error))
	{
		Refuse(isBlend3 ? "terrain-blend3-draw" : "terrain-road-draw", error);
		return false;
	}
	return true;
}

bool W3DLayerTerrainScene::Submit_Blend3(const VertexFormatXYZNDUV2 *vertices, unsigned vertexCount,
	const std::uint16_t *indices, unsigned indexCount, TextureClass *baseTexture,
	TextureClass *noise1Texture, TextureClass *noise2Texture, const WorldHeightMap *map,
	const ShaderClass &shader)
{
	if (!SceneActive || !vertices || vertexCount == 0 || !indices || indexCount == 0)
		return false;
	if (!ActiveCamera.valid)
	{
		Refuse("terrain-blend3-camera");
		return false;
	}
	const auto vbBytes = static_cast<std::uint32_t>(vertexCount * sizeof(VertexFormatXYZNDUV2));
	const auto ibBytes = static_cast<std::uint32_t>(indexCount * sizeof(std::uint16_t));
	const Render::TransientAllocation vb = Layer.Allocate_Transient(Render::BufferUsage::Vertex, vbBytes);
	const Render::TransientAllocation ib = Layer.Allocate_Transient(Render::BufferUsage::Index, ibBytes);
	if (!vb || !ib)
	{
		Refuse("terrain-blend3-staging");
		return false;
	}
	std::memcpy(vb.cpu, vertices, vbBytes);
	std::memcpy(ib.cpu, indices, ibBytes);

	ResolvedGeometry geometry;
	geometry.fvf = DX8_FVF_XYZNDUV2;
	geometry.vertexBuffer = vb.buffer;
	geometry.vertexOffset = vb.offset;
	geometry.indexBuffer = ib.buffer;
	geometry.indexOffset = ib.offset;
	return Submit_Road_Call(true, true, geometry, indexCount, baseTexture, noise1Texture, noise2Texture, map, shader);
}

bool W3DLayerTerrainScene::Submit_Road(DX8VertexBufferClass *vb, DX8IndexBufferClass *ib, unsigned indexCount,
	TextureClass *baseTexture, TextureClass *noise1Texture, TextureClass *noise2Texture,
	const WorldHeightMap *map, const ShaderClass &shader)
{
	if (!SceneActive || indexCount == 0)
		return false;
	if (!ActiveCamera.valid)
	{
		Refuse("terrain-road-camera");
		return false;
	}
	ResolvedGeometry geometry;
	if (!Read_Static_Geometry(vb, ib, geometry))
	{
		Refuse("terrain-road-geometry");
		return false;
	}
	return Submit_Road_Call(false, false, geometry, indexCount, baseTexture, noise1Texture, noise2Texture, map, shader);
}

bool W3DLayerTerrainScene::Submit_Scorch(DX8VertexBufferClass *vb, DX8IndexBufferClass *ib, unsigned indexCount,
	TextureClass *scorchTexture, const ShaderClass &shader)
{
	if (!SceneActive || indexCount == 0)
		return false;
	if (!ActiveCamera.valid)
	{
		Refuse("terrain-scorch-camera");
		return false;
	}
	ResolvedGeometry geometry;
	if (!Read_Static_Geometry(vb, ib, geometry))
	{
		Refuse("terrain-scorch-geometry");
		return false;
	}
	const Render::TextureId textureId = Bind_Texture(scorchTexture);
	if (!textureId)
	{
		Refuse("terrain-scorch-texture");
		return false;
	}
	W3DLayerTerrainDecalCall call;
	call.fvf = geometry.fvf;
	call.vertexBuffer = geometry.vertexBuffer;
	call.vertexOffset = geometry.vertexOffset;
	call.indexBuffer = geometry.indexBuffer;
	call.indexOffset = geometry.indexOffset;
	call.indexCount = indexCount;
	call.firstIndex = geometry.firstIndex;
	call.baseVertex = geometry.baseVertex;
	Fill_Identity(call.world);
	std::memcpy(call.view, ActiveCamera.view, sizeof(call.view));
	std::memcpy(call.projection, ActiveCamera.projection, sizeof(call.projection));
	call.texture = textureId;
	call.isTrack = false;
	call.cull = Cull_From_Shader(shader);
	call.sampler = RetailShadowLayer::Terrain_Scorch_Sampler(TheGlobalData && TheGlobalData->m_bilinearTerrainTex,
		TheGlobalData && TheGlobalData->m_trilinearTerrainTex);
	std::string error;
	if (!Draw->Draw_Scorch_Or_Track_Pass(call, &error))
	{
		Refuse("terrain-scorch-draw", error);
		return false;
	}
	return true;
}

void W3DLayerTerrainScene::Record_Decal_Vertices(unsigned firstVertex, std::span<const std::byte> bytes)
{
	ScratchData->decalVertices.Write(std::size_t(firstVertex) * sizeof(VertexFormatXYZDUV1), bytes);
}

void W3DLayerTerrainScene::Record_Decal_Indices(unsigned firstIndex, std::span<const std::uint16_t> indices)
{
	ScratchData->decalIndices.Write(std::size_t(firstIndex) * sizeof(std::uint16_t), std::as_bytes(indices));
}

bool W3DLayerTerrainScene::Submit_Projected_Decal(unsigned firstVertex, unsigned vertexCount,
	unsigned firstIndex, unsigned indexCount, TextureClass *texture, ShadowType type)
{
	if (!SceneActive || indexCount == 0 || ShaderClass::Is_Backface_Culling_Inverted())
		return false;
	if (!ActiveCamera.valid)
	{
		Refuse("projected-decal-camera");
		return false;
	}
	RetailShadowLayer::DecalBlend blend;
	if (type & SHADOW_ALPHA_DECAL)
		blend = RetailShadowLayer::DecalBlend::Alpha;
	else if (type & SHADOW_ADDITIVE_DECAL)
		blend = RetailShadowLayer::DecalBlend::Additive;
	else if (type & SHADOW_DECAL)
		blend = RetailShadowLayer::DecalBlend::Multiplicative;
	else
	{
		Refuse("projected-decal-blend");
		return false;
	}
	const auto vertices = ScratchData->decalVertices.Read(std::size_t(firstVertex) * sizeof(VertexFormatXYZDUV1),
		std::size_t(vertexCount) * sizeof(VertexFormatXYZDUV1));
	const auto indices = ScratchData->decalIndices.Read(std::size_t(firstIndex) * sizeof(std::uint16_t),
		std::size_t(indexCount) * sizeof(std::uint16_t));
	if (vertices.empty() || indices.empty())
	{
		Refuse("projected-decal-geometry");
		return false;
	}
	const auto textureId = Bind_Texture(texture);
	if (!textureId)
	{
		Refuse("projected-decal-texture");
		return false;
	}
	const auto vb = Layer.Allocate_Transient(Render::BufferUsage::Vertex, static_cast<std::uint32_t>(vertices.size()));
	const auto ib = Layer.Allocate_Transient(Render::BufferUsage::Index, static_cast<std::uint32_t>(indices.size()));
	if (!vb || !ib)
	{
		Refuse("projected-decal-transient");
		return false;
	}
	std::memcpy(vb.cpu, vertices.data(), vertices.size());
	std::memcpy(ib.cpu, indices.data(), indices.size());

	W3DLayerTerrainDecalCall call;
	call.fvf = RetailShadowLayer::DecalFvf;
	call.vertexBuffer = vb.buffer;
	call.vertexOffset = vb.offset;
	call.indexBuffer = ib.buffer;
	call.indexOffset = ib.offset;
	call.indexCount = indexCount;
	Fill_Identity(call.world);
	std::memcpy(call.view, ActiveCamera.view, sizeof(call.view));
	std::memcpy(call.projection, ActiveCamera.projection, sizeof(call.projection));
	call.texture = textureId;
	call.cull = Render::CullMode::Front;
	const auto &state = DX8Wrapper::Tracked_State();
	const auto pointFilter = [&](unsigned slot) {
		return state.Value(Render::Stage_State_Slot(0, slot)).value_or(D3DTEXF_LINEAR) == D3DTEXF_POINT;
	};
	const auto &filter = texture->Get_Filter();
	call.sampler.addressU = filter.Get_U_Addr_Mode() == TextureFilterClass::TEXTURE_ADDRESS_CLAMP
		? Render::AddressMode::Clamp : Render::AddressMode::Wrap;
	call.sampler.addressV = filter.Get_V_Addr_Mode() == TextureFilterClass::TEXTURE_ADDRESS_CLAMP
		? Render::AddressMode::Clamp : Render::AddressMode::Wrap;
	call.sampler.minFilter = pointFilter(D3DTSS_MINFILTER) ? Render::Filter::Nearest : Render::Filter::Linear;
	call.sampler.magFilter = pointFilter(D3DTSS_MAGFILTER) ? Render::Filter::Nearest : Render::Filter::Linear;
	call.sampler.mipFilter = Render::MipFilter::None;
	if (state.Value(Render::Stage_State_Slot(0, D3DTSS_MINFILTER)) == D3DTEXF_ANISOTROPIC)
		call.sampler.maxAnisotropy = state.Value(Render::Stage_State_Slot(0, D3DTSS_MAXANISOTROPY)).value_or(1);
	std::string error;
	if (!Draw->Draw_Projected_Decal(call, blend, &error))
	{
		Refuse("projected-decal-draw", error);
		return false;
	}
	return true;
}

Render::TransientAllocation W3DLayerTerrainScene::Stage_Track_Vertices(const VertexFormatXYZDUV1 *vertices,
	unsigned vertexCount)
{
	if (!SceneActive || !vertices || vertexCount == 0)
		return {};
	const auto bytes = static_cast<std::uint32_t>(vertexCount * sizeof(VertexFormatXYZDUV1));
	const Render::TransientAllocation allocation = Layer.Allocate_Transient(Render::BufferUsage::Vertex, bytes);
	if (!allocation)
	{
		Refuse("terrain-track-staging");
		return {};
	}
	std::memcpy(allocation.cpu, vertices, bytes);
	return allocation;
}

bool W3DLayerTerrainScene::Submit_Track(const Render::TransientAllocation &stagedVertices, DX8IndexBufferClass *ib,
	unsigned indexCount, int baseVertex, const Matrix3D &worldTransform,
	TextureClass *trackTexture, const ShaderClass &shader)
{
	if (!SceneActive || indexCount == 0)
		return false;
	if (!ActiveCamera.valid)
	{
		Refuse("terrain-track-camera");
		return false;
	}
	if (!stagedVertices || !ib)
	{
		Refuse("terrain-track-geometry");
		return false;
	}
	const Render::BufferId indexBuffer = Buffers.Bind(ib->Get_DX8_Index_Buffer());
	if (!indexBuffer)
	{
		Refuse("terrain-track-geometry");
		return false;
	}
	const Render::TextureId textureId = Bind_Texture(trackTexture);
	if (!textureId)
	{
		Refuse("terrain-track-texture");
		return false;
	}
	W3DLayerTerrainDecalCall call;
	call.fvf = DX8_FVF_XYZDUV1;
	call.vertexBuffer = stagedVertices.buffer;
	call.vertexOffset = stagedVertices.offset;
	call.indexBuffer = indexBuffer;
	call.indexOffset = 0;
	call.indexCount = indexCount;
	call.firstIndex = 0;
	call.baseVertex = baseVertex;
	Copy_Matrix3D_RowMajor(worldTransform, call.world);
	std::memcpy(call.view, ActiveCamera.view, sizeof(call.view));
	std::memcpy(call.projection, ActiveCamera.projection, sizeof(call.projection));
	call.texture = textureId;
	call.isTrack = true;
	call.cull = Cull_From_Shader(shader);
	std::string error;
	if (!Draw->Draw_Scorch_Or_Track_Pass(call, &error))
	{
		Refuse("terrain-track-draw", error);
		return false;
	}
	return true;
}
