#include "W3DDevice/GameClient/HeightMap.h"

#include "Common/GlobalData.h"
#include "GameClient/GameClient.h"
#include "GameClient/Snow.h"
#include "GameClient/TerrainNormalCache.h"
#include "GameLogic/TerrainLogic.h"
#include "W3DDevice/GameClient/RetailEffectInput.h"
#include "W3DDevice/GameClient/RetailTerrainShadow.h"
#include "W3DDevice/GameClient/TerrainTex.h"
#include "W3DDevice/GameClient/W3DLayerTerrainScene.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/renderstats.h"
#include "WW3D2/texture.h"
#include "d3dx8math.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string_view>

namespace
{

void pushQuad(std::vector<uint32_t> &indices, uint32_t base)
{
	indices.insert(indices.end(), {base, base + 2, base + 3, base, base + 1, base + 2});
}

bool heldCheckWanted()
{
	static const bool wanted = std::getenv("GENERALSX_TEST_TERRAIN_HELD_CHECK") != nullptr;
	return wanted;
}

bool heldBumpSkipped(std::string_view input)
{
	static const char *skip = std::getenv("GENERALSX_TEST_TERRAIN_HELD_SKIP");
	return skip != nullptr && input == skip;
}

bool sameSpan(const std::vector<RetailFX::TerrainVertex> &copy, const std::vector<RetailFX::TerrainVertex> &vertices,
	std::size_t start, std::size_t end)
{
	return copy.size() == end - start &&
		(copy.empty() || std::memcmp(copy.data(), vertices.data() + start, copy.size() * sizeof(RetailFX::TerrainVertex)) == 0);
}

std::atomic<std::uint64_t> nextHeldSerial{1};
std::atomic<RetailFX::HeldArrayObserver *> heldArrayObserver{nullptr};

}

void RetailFX::Set_Held_Array_Observer(HeldArrayObserver *observer)
{
	heldArrayObserver.store(observer);
}

RetailFX::HeldArrayObserver *RetailFX::Held_Array_Observer_For_Draw()
{
	return DX8Wrapper::Observer_Thread() ? heldArrayObserver.load() : nullptr;
}

void RetailFX::Release_Held_Array(std::uint64_t serial)
{
	if (auto *observer = heldArrayObserver.load())
		observer->Held_Released(serial);
}

std::uint64_t RetailFX::Next_Held_Serial()
{
	return nextHeldSerial.fetch_add(1);
}

struct RetailTerrainKey
{
	float lightScale[3] = {};
	float sun[3] = {};
	float direction[3] = {};
	float taintColor[3] = {};
	float encodingScale = 0.0f;
	std::uint64_t taintRevision = 0;
	bool applyTaint = false;
	bool shadowReady = false;

	bool operator==(const RetailTerrainKey &) const = default;
};

struct RetailTerrainBlock
{
	std::uint64_t baseSerial = RetailFX::Next_Held_Serial();
	std::uint64_t blendSerial = RetailFX::Next_Held_Serial();
	std::uint64_t generation = 0;
	std::uint64_t backupGeneration = 0;
	std::uint64_t keyGeneration = 0;
	std::size_t baseStart = 0;
	std::size_t baseEnd = 0;
	std::size_t blendStart = 0;
	std::size_t blendEnd = 0;
	std::uint64_t checkedGeneration = 0;
	std::vector<RetailFX::TerrainVertex> checkBase;
	std::vector<RetailFX::TerrainVertex> checkBlend;
};

class RetailTerrainRuntime
{
public:
	RetailTerrainRuntime() : serial(RetailFX::Next_Held_Serial()) {}
	~RetailTerrainRuntime()
	{
		RetailFX::Release_Held_Array(serial);
		for (const auto &block : blocks)
		{
			RetailFX::Release_Held_Array(block.baseSerial);
			RetailFX::Release_Held_Array(block.blendSerial);
		}
	}
	RetailTerrainRuntime(const RetailTerrainRuntime &) = delete;
	RetailTerrainRuntime &operator=(const RetailTerrainRuntime &) = delete;

	std::unique_ptr<RetailFX::NativePass> pass;
	std::unique_ptr<RetailFX::NativePass> shadowPass;
	std::vector<RetailFX::TerrainVertex> base;
	std::vector<RetailFX::TerrainVertex> blend;
	std::vector<RetailFX::TerrainVertex> third;
	std::vector<uint32_t> indices;
	std::vector<uint32_t> blendIndices;
	std::vector<uint32_t> thirdIndices;
	std::vector<uint32_t> blockIndices;
	std::vector<RetailTerrainBlock> blocks;
	RetailTerrainKey key;
	std::uint64_t keyGeneration = 0;
	std::uint64_t serial = 0;
	bool drew = false;
	bool drewShadow = false;
	bool failed = false;
	TerrainLogic::RetailTaintSnapshot taint;
	TerrainNormalCache<Coord3D> normals;
	TerrainNormalCache<Coord3D> extraBlendNormals;
	const WorldHeightMap *builtMap = nullptr;
};

void HeightMapRenderObjClass::loadRetailTerrainPass(void *device)
{
	if (m_retailTerrainRuntime)
		return;
	m_retailTerrainRuntime = std::make_shared<RetailTerrainRuntime>();
	if (const auto effect = RetailFX::loadEffectFile("shaders/compiled/terrain.fxo"))
	{
		m_retailTerrainRuntime->pass = RetailFX::NativePass::makeTerrain(device, *effect, DX8Wrapper::Create_Effect_Shader9);
		m_retailTerrainRuntime->shadowPass = RetailFX::NativePass::makeTerrainWithShadows(device, *effect, DX8Wrapper::Create_Effect_Shader9);
	}
	if (!m_retailTerrainRuntime->pass && !m_retailTerrainRuntime->shadowPass)
		std::fprintf(stderr, "[RetailFX] Could not load Terrain Default\n");
}

void HeightMapRenderObjClass::prepareDraw()
{
	BaseHeightMapRenderObjClass::prepareDraw();
	const auto &weather = SnowManager::drawSnapshot();
	m_preparedLightScale = weather.cloudyLightScale;
	if (TheGameClient)
		m_preparedLightScale *= TheGameClient->getScriptWorldLight(TheGameClient->getFrame());
	m_preparedLightningIntensity = weather.lightningIntensity;
	if (!m_map || !m_vertexBufferBackup)
		return;
	if (auto *device = DX8Wrapper::Get_Effect_Device9())
		loadRetailTerrainPass(device);
	if (m_retailTerrainRuntime && TheTerrainLogic)
		TheTerrainLogic->copyRetailTaintSnapshot(m_retailTerrainRuntime->taint);
}

bool HeightMapRenderObjClass::drawRetailTerrain(CameraClass &camera, bool &authoredShadow)
{
	if (!m_map || !m_vertexBufferBackup || !TheTerrainLogic)
		return false;
	auto *device = DX8Wrapper::Get_Effect_Device9();
	if (!device)
		return false;

	loadRetailTerrainPass(device);
	auto &runtime = *m_retailTerrainRuntime;
	if (!runtime.pass && !runtime.shadowPass)
		return false;

	auto *baseTexture = RetailFX::nativeTexture(m_stageZeroTexture);
	auto *cloudTexture = RetailFX::nativeTexture(peekCloudTexture());
	auto *macroTexture = RetailFX::nativeTexture(m_stageThreeTexture);
	if (!baseTexture || !cloudTexture || !macroTexture)
		return false;

	auto *device8 = DX8Wrapper::_Get_D3D_Device8();
	D3DXMATRIX world, view, projection, inverseView, worldView, inverseWorldView, worldViewProjection;
	if (FAILED(device8->GetTransform(D3DTS_WORLD, &world)) || FAILED(device8->GetTransform(D3DTS_VIEW, &view)) ||
		FAILED(device8->GetTransform(D3DTS_PROJECTION, &projection)) || !D3DXMatrixInverse(&inverseView, nullptr, &view))
		return false;
	D3DXMatrixMultiply(&worldView, &world, &view);
	D3DXMatrixMultiply(&worldViewProjection, &worldView, &projection);
	if (!D3DXMatrixInverse(&inverseWorldView, nullptr, &worldView))
		return false;

	const auto fog = RetailFX::fogBindings(device8);
	const auto cloud = W3DShaderManager::getRetailCloudUV();
	const RGBColor lightScale = m_preparedLightScale;
	const float lightning = m_preparedLightningIntensity;
	const bool scaleLight = lightScale.red < 1.0f || lightScale.green < 1.0f || lightScale.blue < 1.0f;
	const bool applyTaint = TheGlobalData->m_taintOn && !runtime.taint.empty();
	const RGBColor &taintColor = TheGlobalData->m_taintColor;
	const auto tintTerrainVertex = [&](uint32_t rgba, float wx, float wy) -> uint32_t {
		float redScale = lightScale.red;
		float greenScale = lightScale.green;
		float blueScale = lightScale.blue;
		bool tinted = scaleLight;
		if (applyTaint)
		{
			const float weight = runtime.taint.weight(wx, wy);
			if (weight > 0.0f)
			{
				redScale *= 1.0f + (taintColor.red - 1.0f) * weight;
				greenScale *= 1.0f + (taintColor.green - 1.0f) * weight;
				blueScale *= 1.0f + (taintColor.blue - 1.0f) * weight;
				tinted = true;
			}
		}
		if (!tinted)
			return rgba;
		const auto scaleChannel = [rgba](unsigned shift, float factor) {
			const float scaled = static_cast<float>((rgba >> shift) & 255u) * factor;
			return static_cast<uint32_t>(std::clamp(scaled, 0.0f, 255.0f) + 0.5f) << shift;
		};
		return (rgba & 0xff000000u) | scaleChannel(16, redScale) |
			scaleChannel(8, greenScale) | scaleChannel(0, blueScale);
	};
	RGBColor sun = TheGlobalData->m_terrainDiffuse[0];
	if (scaleLight)
	{
		sun *= lightScale;
	}
	const auto &direction = TheGlobalData->m_terrainLightPos[0];
	Vector3 sunRay(-direction.x, -direction.y, -direction.z);
	sunRay.Normalize();
	const float encodingScale = m_map->usesRetailOverbright() ? 0.5f : 1.0f;
	const auto encodeFill = [&](uint32_t baked, const Coord3D &normal, float sourceScale) {
		const float direct = std::clamp(sunRay.X * normal.x + sunRay.Y * normal.y + sunRay.Z * normal.z, 0.0f, 1.0f);
		const auto channel = [baked, direct, sourceScale, encodingScale](unsigned shift, float intensity) {
			const float original = static_cast<float>((baked >> shift) & 255u) * sourceScale;
			const float fill = original - direct * intensity * encodingScale * 255.0f;
			return static_cast<uint32_t>(std::clamp(fill, 0.0f, 255.0f) + 0.5f) << shift;
		};
		return (baked & 0xff000000u) | channel(16, sun.red) | channel(8, sun.green) | channel(0, sun.blue);
	};
	D3DXMATRIX worldToShadow;
	float shadowTexel = 0.0f;
	void *shadowTexture = nullptr;
	const bool legacyShore = TheGlobalData->m_showSoftWaterEdge && m_numShoreLineTiles > 0;
	bool shadowReady = runtime.shadowPass && TheRetailTerrainShadow && !legacyShore &&
		TheGlobalData->m_use3WayTerrainBlends != 2 &&
		TheRetailTerrainShadow->getAuthoredShadow(shadowTexture, worldToShadow, shadowTexel);
	void *thirdAtlas = nullptr;
	runtime.third.clear();
	runtime.thirdIndices.clear();
	if (shadowReady && TheGlobalData->m_use3WayTerrainBlends && m_numExtraBlendTiles)
	{
		const Int minX = m_map->getDrawOrgX(), minY = m_map->getDrawOrgY();
		const Int maxX = std::min(minX + m_map->getDrawWidth(), m_map->getXExtent()) - 1;
		const Int maxY = std::min(minY + m_map->getDrawHeight(), m_map->getYExtent()) - 1;
		const Int border = m_map->getBorderSizeInline();
		const auto *heights = m_map->getDataPtr();
		for (Int i = 0; i < m_numExtraBlendTiles; ++i)
		{
			const Int x = m_extraBlendTilePositions[i] & 0xffff, y = m_extraBlendTilePositions[i] >> 16;
			if (x < minX || x >= maxX || y < minY || y >= maxY)
				continue;
			Real u[4], v[4];
			UnsignedByte alpha[4];
			Bool flip, cliff;
			if (!m_map->getExtraAlphaUVData(x, y, u, v, alpha, &flip, &cliff))
				continue;
			if (std::none_of(std::begin(alpha), std::end(alpha), [](auto value) { return value != 0; }))
			{
				shadowReady = false;
				break;
			}
			const auto first = static_cast<uint32_t>(runtime.third.size());
			const Int px[] = {x, x + 1, x + 1, x};
			const Int py[] = {y, y, y + 1, y + 1};
			for (Int corner = 0; corner < 4; ++corner)
			{
				const float wx = static_cast<float>(px[corner] - border) * MAP_XY_FACTOR;
				const float wy = static_cast<float>(py[corner] - border) * MAP_XY_FACTOR;
				const float z = m_map->toWorldHeight(heights[px[corner] + py[corner] * m_map->getXExtent()]);
				const Coord3D normal = runtime.extraBlendNormals.at(runtime.third.size(), wx, wy, TheTerrainLogic->heightField());
				const uint32_t color = tintTerrainVertex((getStaticDiffuse(px[corner], py[corner]) & 0xffffffu) | (uint32_t(alpha[corner]) << 24), wx, wy);
				runtime.third.push_back({{wx, wy, z}, {normal.x, normal.y, normal.z}, color, {u[corner], v[corner]},
					encodeFill(color, normal, encodingScale)});
			}
			const auto z = [&](int offset) { return runtime.third[first + offset].position[2]; };
			if (flip || (cliff && std::abs(z(0) - z(2)) > std::abs(z(1) - z(3))))
				runtime.thirdIndices.insert(runtime.thirdIndices.end(), {first + 1, first + 3, first, first + 1, first + 2, first + 3});
			else
				pushQuad(runtime.thirdIndices, first);
		}
		if (shadowReady && !runtime.thirdIndices.empty())
		{
			thirdAtlas = RetailFX::nativeTexture(m_stageOneTexture);
			shadowReady = thirdAtlas != nullptr;
		}
	}
	const auto setBinding = [&](const RetailFX::Binding &binding, std::span<RetailFX::Register> floats, std::span<int> bools) {
		if (!bools.empty() || floats.empty())
			return;
		const auto &name = binding.name;
		if (name == "World")
			RetailFX::writeMatrix(floats, world);
		else if (name == "WorldI")
			RetailFX::writeMatrix(floats, world);
		else if (name == "WorldViewI")
			RetailFX::writeMatrix(floats, inverseWorldView);
		else if (name == "WorldViewProjection")
			RetailFX::writeMatrix(floats, worldViewProjection);
		else if (name == "ViewI")
			RetailFX::writeMatrix(floats, inverseView);
		else if (name == "Cloud")
			floats[0] = cloud;
		else if (name == "LightningColor")
			floats[0] = {lightning, lightning, lightning, 0.0f};
		else if (name == "ShadowInfo" && shadowReady)
		{
			RetailFX::writeMatrix(floats, worldToShadow);
			if (floats.size() > 4)
				floats[4] = {0.0f, 0.0f, shadowTexel, shadowTexel};
		}
		else if (name == "MainDirectionalLight")
		{
			floats[0] = {sun.red, sun.green, sun.blue, 0.0f};
			if (floats.size() > 1)
				floats[1] = {-direction.x, -direction.y, -direction.z, 0.0f};
		}
		else if (name == "Fog")
			std::copy_n(fog.begin(), std::min(fog.size(), floats.size()), floats.begin());
		else if (name == "MapBorderWidth")
			floats[0][0] = m_map->getBorderSizeInline() * MAP_XY_FACTOR;
		else if (name == "MapSize")
		{
			const Int border = m_map->getBorderSizeInline() * 2;
			floats[0] = {static_cast<float>(m_map->getXExtent() - border) * MAP_XY_FACTOR,
				static_cast<float>(m_map->getYExtent() - border) * MAP_XY_FACTOR, 0.0f, 0.0f};
		}
		else if (name == "IsMacroTextureStrechedToMapSize")
			floats[0][0] = m_map->isRetailMacroStretched() ? 1.0f : 0.0f;
		else if (name == "IsRenderingOverbright")
			floats[0][0] = m_map->usesRetailOverbright() ? 1.0f : 0.0f;
	};
	const auto getTexture = [&](std::string_view name) -> void * {
		if (name == "BaseTexture") return baseTexture;
		if (name == "CloudTexture") return cloudTexture;
		if (name == "MacroTexture") return macroTexture;
		if (name == "ShadowMap") return shadowTexture;
		return nullptr;
	};

	RetailTerrainKey key;
	if (!heldBumpSkipped("light"))
	{
		key.lightScale[0] = lightScale.red;
		key.lightScale[1] = lightScale.green;
		key.lightScale[2] = lightScale.blue;
		key.sun[0] = sun.red;
		key.sun[1] = sun.green;
		key.sun[2] = sun.blue;
	}
	key.direction[0] = direction.x;
	key.direction[1] = direction.y;
	key.direction[2] = direction.z;
	key.taintColor[0] = taintColor.red;
	key.taintColor[1] = taintColor.green;
	key.taintColor[2] = taintColor.blue;
	key.encodingScale = encodingScale;
	key.applyTaint = applyTaint;
	key.taintRevision = applyTaint && !heldBumpSkipped("taint") ? runtime.taint.revision : 0;
	key.shadowReady = shadowReady;
	if (runtime.keyGeneration == 0 || !(key == runtime.key))
	{
		runtime.key = key;
		++runtime.keyGeneration;
	}

	const auto blockCount = static_cast<std::size_t>(m_numVBTilesX * m_numVBTilesY);
	bool anyBlockChanged = heldCheckWanted() || runtime.builtMap != m_map || runtime.blocks.size() != blockCount || runtime.base.empty();
	while (runtime.blocks.size() > blockCount)
	{
		RetailFX::Release_Held_Array(runtime.blocks.back().baseSerial);
		RetailFX::Release_Held_Array(runtime.blocks.back().blendSerial);
		runtime.blocks.pop_back();
	}
	runtime.blocks.resize(blockCount);

	for (Int y = 0; y < m_numVBTilesY; ++y)
	{
		for (Int x = 0; x < m_numVBTilesX; ++x)
		{
			auto &block = runtime.blocks[static_cast<std::size_t>(y * m_numVBTilesX + x)];
			const std::uint64_t backupGeneration = heldBumpSkipped("backup") ? 0 : backupBlockGeneration(x, y);
			if (block.generation == 0 || block.backupGeneration != backupGeneration || block.keyGeneration != runtime.keyGeneration)
			{
				block.backupGeneration = backupGeneration;
				block.keyGeneration = runtime.keyGeneration;
				++block.generation;
				anyBlockChanged = true;
			}
		}
	}
	if (anyBlockChanged)
	{
		runtime.builtMap = m_map;
		runtime.base.clear();
		runtime.blend.clear();
		runtime.indices.clear();
		runtime.blendIndices.clear();
		for (Int y = 0; y < m_numVBTilesY; ++y)
		{
			for (Int x = 0; x < m_numVBTilesX; ++x)
			{
				auto &block = runtime.blocks[static_cast<std::size_t>(y * m_numVBTilesX + x)];
				block.baseStart = runtime.base.size();
				block.blendStart = runtime.blend.size();
				const auto *source = getVertexBufferBackup(x, y);
				const Int rows = y + 1 == m_numVBTilesY && m_numBlockRowsInLastVB ? m_numBlockRowsInLastVB : VERTEX_BUFFER_TILE_LENGTH;
				const Int columns = x + 1 == m_numVBTilesX && m_numBlockColumnsInLastVB ? m_numBlockColumnsInLastVB : VERTEX_BUFFER_TILE_LENGTH;
				for (Int row = 0; row < rows; ++row)
				{
					for (Int col = 0; col < columns; ++col)
					{
						const auto *quad = source + (row * VERTEX_BUFFER_TILE_LENGTH + col) * 4;
						const bool blended = std::any_of(quad, quad + 4, [](const auto &vertex) { return vertex.diffuse & 0xff000000u; });
						pushQuad(runtime.indices, static_cast<uint32_t>(runtime.base.size()));
						if (blended)
							pushQuad(runtime.blendIndices, static_cast<uint32_t>(runtime.blend.size()));
						for (Int i = 0; i < 4; ++i)
						{
							const auto &input = quad[i];
							const Coord3D normal = runtime.normals.at(runtime.base.size(), input.x, input.y, TheTerrainLogic->heightField());
							const auto color = tintTerrainVertex(static_cast<uint32_t>(input.diffuse), input.x, input.y);
							const auto fill = shadowReady ? encodeFill(color, normal, 1.0f) : color;
							RetailFX::TerrainVertex vertex{{input.x, input.y, input.z}, {normal.x, normal.y, normal.z},
								color | 0xff000000u, {input.u1, input.v1}, fill | 0xff000000u};
							runtime.base.push_back(vertex);
							if (blended)
							{
								vertex.diffuse = color;
								vertex.fill = fill;
								vertex.uv[0] = input.u2;
								vertex.uv[1] = input.v2;
								runtime.blend.push_back(vertex);
							}
						}
					}
				}
				block.baseEnd = runtime.base.size();
				block.blendEnd = runtime.blend.size();
			}
		}
	}
	RenderStats::instance().terrainNormals.fetch_add(runtime.normals.takeComputed() + runtime.extraBlendNormals.takeComputed(),
		std::memory_order_relaxed);
	const DWORD colorWrite = DX8Wrapper::Get_DX8_Render_State(D3DRS_COLORWRITEENABLE);
	const DWORD zWrite = DX8Wrapper::Get_DX8_Render_State(D3DRS_ZWRITEENABLE);
	const DWORD zFunc = DX8Wrapper::Get_DX8_Render_State(D3DRS_ZFUNC);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_COLORWRITEENABLE, 0);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZWRITEENABLE, TRUE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	renderTerrainPass(&camera);
	if (auto *terrainScene = W3DLayerTerrainScene::Active(); terrainScene && Is_Hidden() == 0)
	{
		W3DLayerTerrainScene::ScopedCamera cameraScope(terrainScene, &camera);
		for (Int y = 0; y < m_numVBTilesY; ++y)
			for (Int x = 0; x < m_numVBTilesX; ++x)
				terrainScene->Submit_Depth_Prepass(getVertexBufferTile(x, y), m_indexBuffer,
					static_cast<unsigned>(HEIGHTMAP_POLYGON_NUM * 3), m_shaderClass);
	}
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZFUNC, zFunc);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZWRITEENABLE, zWrite);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_COLORWRITEENABLE, colorWrite);

	if (heldCheckWanted())
	{
		std::size_t same = 0;
		std::size_t replaced = 0;
		std::size_t stale = 0;
		for (auto &block : runtime.blocks)
		{
			if (block.checkedGeneration == block.generation)
			{
				const bool equal = sameSpan(block.checkBase, runtime.base, block.baseStart, block.baseEnd) &&
					sameSpan(block.checkBlend, runtime.blend, block.blendStart, block.blendEnd);
				++(equal ? same : stale);
				if (equal)
					continue;
			}
			else
				++replaced;
			block.checkedGeneration = block.generation;
			block.checkBase.assign(runtime.base.begin() + block.baseStart, runtime.base.begin() + block.baseEnd);
			block.checkBlend.assign(runtime.blend.begin() + block.blendStart, runtime.blend.begin() + block.blendEnd);
		}
		std::fprintf(stderr, "TEST terrain-held-check frame=%u blocks=%zu same=%zu replaced=%zu stale=%zu\n",
			TheGameClient ? TheGameClient->getFrame() : 0u, runtime.blocks.size(), same, replaced, stale);
	}
	if (runtime.blockIndices.empty())
		for (uint32_t quad = 0; quad < VERTEX_BUFFER_TILE_LENGTH * VERTEX_BUFFER_TILE_LENGTH; ++quad)
			pushQuad(runtime.blockIndices, quad * 4);
	auto *heldObserver = RetailFX::Held_Array_Observer_For_Draw();
	const std::uint64_t heldIndexBytes = runtime.blockIndices.size() * sizeof(runtime.blockIndices[0]);
	bool blocksHeld = heldObserver &&
		heldObserver->Held_Prepare(runtime.serial, 1, "effect-terrain-quad-indices", nullptr, 0, runtime.blockIndices.data(),
			static_cast<std::uint32_t>(heldIndexBytes));
	const auto holdSpan = [&](std::uint64_t serial, std::uint64_t generation, const std::vector<RetailFX::TerrainVertex> &vertices,
		std::size_t start, std::size_t end) {
		if (start == end)
			return true;
		const auto bytes = static_cast<std::uint32_t>((end - start) * sizeof(RetailFX::TerrainVertex));
		return heldObserver->Held_Prepare(serial, generation, "effect-terrain-block", vertices.data() + start, bytes, nullptr, 0);
	};
	for (const auto &block : runtime.blocks)
	{
		if (!blocksHeld)
			break;
		blocksHeld = holdSpan(block.baseSerial, block.generation, runtime.base, block.baseStart, block.baseEnd) &&
			holdSpan(block.blendSerial, block.generation, runtime.blend, block.blendStart, block.blendEnd);
	}
	const auto markHeldDrawn = [&]() {
		heldObserver->Held_Drawn(runtime.serial, "effect-terrain-quad-indices", heldIndexBytes);
		for (const auto &block : runtime.blocks)
		{
			if (block.baseEnd != block.baseStart)
				heldObserver->Held_Drawn(block.baseSerial, "effect-terrain-block",
					(block.baseEnd - block.baseStart) * sizeof(RetailFX::TerrainVertex));
			if (block.blendEnd != block.blendStart)
				heldObserver->Held_Drawn(block.blendSerial, "effect-terrain-block",
					(block.blendEnd - block.blendStart) * sizeof(RetailFX::TerrainVertex));
		}
	};

	authoredShadow = shadowReady && runtime.shadowPass->drawTerrain(device, runtime.base, runtime.indices,
		runtime.blend, runtime.blendIndices, setBinding, getTexture, runtime.third, runtime.thirdIndices, thirdAtlas);
	if (authoredShadow)
	{
		m_numVisibleExtraBlendTiles = static_cast<Int>(runtime.third.size() / 4);
		if (blocksHeld)
		{
			markHeldDrawn();
			DX8Wrapper::User_Pointer_Drawn("effect-terrain", {User_Pointer_Span(runtime.third)},
				{User_Pointer_Span(runtime.thirdIndices)});
		}
		else
			DX8Wrapper::User_Pointer_Drawn("effect-terrain",
				{User_Pointer_Span(runtime.base), User_Pointer_Span(runtime.blend), User_Pointer_Span(runtime.third)},
				{User_Pointer_Span(runtime.indices), User_Pointer_Span(runtime.blendIndices), User_Pointer_Span(runtime.thirdIndices)});
	}
	const bool drawnPlain = !authoredShadow && runtime.pass && runtime.pass->drawTerrain(device, runtime.base, runtime.indices,
		runtime.blend, runtime.blendIndices, setBinding, getTexture);
	if (drawnPlain && blocksHeld)
		markHeldDrawn();
	else if (drawnPlain)
		DX8Wrapper::User_Pointer_Drawn("effect-terrain", {User_Pointer_Span(runtime.base), User_Pointer_Span(runtime.blend)},
			{User_Pointer_Span(runtime.indices), User_Pointer_Span(runtime.blendIndices)});
	const bool drawn = authoredShadow || drawnPlain;
	if (drawn)
	{
		if (auto *terrainScene = W3DLayerTerrainScene::Active())
		{
			W3DLayerTerrainScene::ScopedCamera cameraScope(terrainScene, &camera);
			float layerWorld[4][4] = {};
			float layerView[4][4] = {};
			float layerInvView[4][4] = {};
			float layerProjection[4][4] = {};
			float layerViewProjection[4][4] = {};
			W3DLayerTerrainScene::Camera_Effect_Matrices(camera, layerWorld, layerView, layerInvView,
				layerProjection, layerViewProjection);
			const auto layerFog = W3DLayerTerrainScene::Fog_From_Scene(Scene);
			const auto layerSetBinding = [&](const RetailFX::Binding &binding, std::span<RetailFX::Register> floats,
				std::span<int> bools) {
				if (!bools.empty() || floats.empty())
					return;
				const auto &name = binding.name;
				if (name == "World" || name == "WorldI")
					W3DLayerTerrainScene::Write_Matrix_Registers(floats, layerWorld);
				else if (name == "WorldViewI" || name == "ViewI")
					W3DLayerTerrainScene::Write_Matrix_Registers(floats, layerInvView);
				else if (name == "WorldViewProjection")
					W3DLayerTerrainScene::Write_Matrix_Registers(floats, layerViewProjection);
				else if (name == "Fog")
					std::copy_n(layerFog.begin(), std::min(layerFog.size(), floats.size()), floats.begin());
				else
					setBinding(binding, floats, bools);
			};

			std::vector<W3DLayerRetailTerrainBlockSerials> blockSerials;
			blockSerials.reserve(runtime.blocks.size());
			for (const auto &block : runtime.blocks)
			{
				W3DLayerRetailTerrainBlockSerials entry;
				entry.baseSerial = block.baseSerial;
				entry.baseIndexCount = static_cast<std::uint32_t>(((block.baseEnd - block.baseStart) / 4) * 6);
				entry.blendSerial = block.blendSerial;
				entry.blendIndexCount = static_cast<std::uint32_t>(((block.blendEnd - block.blendStart) / 4) * 6);
				blockSerials.push_back(entry);
			}
			W3DLayerRetailTerrainTextures layerTextures;
			layerTextures.base = m_stageZeroTexture;
			layerTextures.cloud = peekCloudTexture();
			layerTextures.macro = m_stageThreeTexture;
			layerTextures.thirdAtlas = authoredShadow ? m_stageOneTexture : nullptr;
			layerTextures.shadowMap = authoredShadow ? shadowTexture : nullptr;
			terrainScene->Submit_Retail_Terrain(authoredShadow, blocksHeld ? runtime.serial : 0, blockSerials,
				authoredShadow ? std::span<const RetailFX::TerrainVertex>(runtime.third)
				               : std::span<const RetailFX::TerrainVertex>{},
				authoredShadow ? std::span<const std::uint32_t>(runtime.thirdIndices)
				               : std::span<const std::uint32_t>{},
				layerSetBinding, layerTextures);
		}
	}
	auto &reported = authoredShadow ? runtime.drewShadow : runtime.drew;
	if (drawn && !reported)
	{
		std::fprintf(stderr, "[RetailFX] Drew Terrain Default%s\n", authoredShadow ? " with authored shadows" : "");
		reported = true;
	}
	if (!drawn && !runtime.failed)
	{
		std::fprintf(stderr, "[RetailFX] Could not bind or draw Terrain Default\n");
		runtime.failed = true;
	}
	return drawn;
}
