#pragma once

#include "W3DDevice/GameClient/RetailMeshRecipe.h"
#include "W3DDevice/GameClient/RetailEffectDraw.h"
#include "WW3D2/RenderDevice.h"
#include "WW3D2/RenderMeshGroups.h"
#include "WW3D2/RenderBonePalettes.h"
#include "WW3D2/RenderInstanceBatches.h"
#include "WW3D2/dx8wrapper.h"

#include <array>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

class W3DLayerBuffers;
class W3DLayerRenderCache;
class W3DLayerTextures;

namespace RetailShader
{
struct FixedDrawState;
struct Constants;
struct Translation;
struct CacheEntry;
struct Interface;
}

class W3DLayerMeshDraw final : public DX8MeshDrawObserver, public RetailFX::LayerMeshObserver
{
public:
	W3DLayerMeshDraw(Render::Device &device, W3DLayerBuffers &buffers, W3DLayerTextures &textures,
		const W3DLayerRenderCache &cache, Render::BonePalettes &palettes, bool liveDefaultMesh, bool nativeWorld);
	~W3DLayerMeshDraw();
	void Begin(const Render::TargetFormats &formats, unsigned frame, bool reflection = false);
	void End(unsigned frame);
	void Check_Readbacks();
	bool Wants_Picture() const { return Audit && !Reflection && Frame == AuditFrame; }
	bool Mesh_Draw(const DX8MeshDraw &draw) override;
	bool Scene_Active() const override { return Active; }
	bool Effect_Scene_Active() const override { return Active; }
	bool Native_World_Active() const override;
	bool Instance_World_Active() const override;
	bool Replaces_Retail_Mesh() const override { return LiveDefaultMesh && Native_World_Active(); }
	void Retail_Mesh_Result(unsigned submitted, unsigned fallback, bool sorted = false) override;
	void Sorted_Default_Mesh_Result(bool submitted) override;
	void Live_Fixed_Mesh_Result(bool sorted, bool submitted) override;
	void Begin_Effect_Batch() override;
	bool End_Effect_Batch(bool prepared) override;
	bool Effect_Shadow_Ready(const void *texture) override;
	bool Effect_Mesh_Draw(const RetailFX::LayerMeshDraw &draw) override;
	void Skin_Fallback(unsigned pass, const char *reason) override;
	bool Draw_Sorted_Instances(std::span<const Render::InstanceDraw> draws) override;
	std::span<RetailFX::NormalMappedVertex> Effect_Vertex_Target(std::size_t count) override;
	bool Wants_Legacy_Registers() const override { return Wants_Picture(); }
	void Flush_Mesh_Runs() override;
	bool Effect_Gpu_Particle_Draw(const RetailFX::LayerGpuParticleDraw &draw) override;
	bool Wants_Sort_Snapshot() const override { return Active && Wants_Picture(); }
	void Ensure_Sorted_Program_Loaded();
	void Prewarm_Effect_Mesh(const std::shared_ptr<const Render::SkinGeometry> &skin,
		const std::shared_ptr<const void> &rigid, std::span<const std::byte> vertices,
		std::span<const std::uint32_t> indices);
	void Prewarm_Fixed_Mesh(MeshModelClass &model);

private:
	struct SortedProgram;
	struct EffectRecipe;
	struct FixedInstanced
	{
		Render::PipelineId pipeline;
		std::vector<unsigned> registers;
		std::vector<Render::MeshRunRegisters> ranges;
	};
	struct RecipeHash
	{
		std::size_t operator()(const std::vector<std::uint32_t> &key) const;
	};
	struct Geometry
	{
		Render::VertexBufferBinding vertices;
		Render::BufferId indices;
		unsigned indexOffset = 0;
		unsigned firstIndex = 0;
		unsigned firstVertex = 0;
	};

	struct CachedTransientGeometry
	{
		Render::BufferId vertices;
		Render::BufferId indices;
		std::uint32_t vertexCapacity = 0;
		std::uint32_t indexCapacity = 0;
		unsigned vertexCount = 0;
		unsigned indexCount = 0;
		std::uint64_t revision = 0;
	};

	struct AuditRow
	{
		std::string model;
		Render::BufferId vertices;
		Render::BufferId indices;
		unsigned vertexOffset = 0;
		unsigned indexOffset = 0;
		std::vector<std::uint8_t> vertexBytes;
		std::vector<std::uint8_t> indexBytes;
		Render::ReadbackId vertexReadback;
		Render::ReadbackId indexReadback;
		bool stateEqual = false;
	};

	struct PreparedEffect
	{
		Geometry geometry;
		Render::PipelineId pipeline;
		Render::UniformBinding vertexUniforms;
		Render::UniformBinding pixelUniforms;
		std::array<Render::TextureBinding, Render::MaxPixelTextures> textures{};
		std::optional<AuditRow> audit;
		const char *label = nullptr;
		std::uint64_t vertexHash = 0;
		std::uint64_t pixelHash = 0;
		unsigned indexCount = 0;
		unsigned vertexCount = 0;
		unsigned meshPass = 0;
		unsigned material = 0;
		std::uint8_t stencilReference = 0;
		bool defaultMesh = false;
		bool held = false;
	};

	struct PairDraw
	{
		Render::MeshRunDraw run;
		std::vector<std::uint8_t> vertexUniforms;
		std::vector<std::uint8_t> pixelUniforms;
		std::vector<float> vertexInstance;
		std::vector<float> pixelInstance;
		std::span<const RetailFX::NormalMappedVertex> vertices;
		const EffectRecipe *recipe = nullptr;
		Geometry geometry;
		bool held = false;
		bool defaultMesh = false;
	};

	struct EffectGroup
	{
		EffectRecipe *recipe = nullptr;
		std::array<RetailFX::Register, 4> fog{};
		std::array<Render::TextureBinding, Render::MaxPixelTextures> textures{};
	};

	struct FixedPipeline
	{
		Render::PipelineId pipeline;
		Render::PipelineDesc desc;
		std::array<Render::TextureBinding, Render::MaxPixelTextures> textures{};
		const RetailShader::Interface *vertex;
		const RetailShader::Interface *pixel;
		std::uint8_t stencilReference;
	};

	struct FixedInstanceRecipe
	{
		RetailFX::FixedMeshRecipe constants;
		Render::MeshRunState state;
		const Render::StaticMesh *mesh;
		std::uint64_t uniformStamp = 0;
		std::uint64_t projectionStamp = 0;
		bool ordered;
	};

	struct MemberEffectSharedState
	{
		std::uint64_t viewStamp = 0;
		std::array<float, 4> shroud{};
		std::array<float, 4> cloud{};
		float shadowTexel = 0.0f;
		std::array<RetailFX::Register, 4> worldToShadow{};

		bool operator==(const MemberEffectSharedState &) const = default;
	};

	struct MemberEffectRecipe
	{
		RetailFX::RetailMeshRecipe recipe;
		MemberEffectSharedState shared;
		std::uint64_t uniformStamp = 0;
		bool usable = false;
	};

	struct ViewCache
	{
		std::array<float, 16> sourceView{};
		std::array<float, 16> sourceProjection{};
		std::array<RetailFX::Register, 4> view{};
		std::array<RetailFX::Register, 4> projection{};
		std::array<RetailFX::Register, 4> inverseView{};
		std::uint64_t stamp = 0;
		bool valid = false;
	};

	bool Prepare_Fixed_Pipeline(const DX8MeshDraw &draw, RetailShader::FixedDrawState &fixed,
		unsigned fvf, unsigned stride, FixedPipeline &result);
	static constexpr std::size_t ViewBlockWords = 7 + Render::MaxColorTargets + 16 * RetailShader::fixedStageCount;
	std::uint64_t Targets_Key() const;
	std::array<std::uint32_t, ViewBlockWords> View_Block() const;
	std::uint32_t Fixed_View_Id();
	std::uint32_t Fixed_State_Id(const Render::StateBlock &states);
	bool Draw_Fixed_Instance(const DX8MeshDraw &draw, unsigned indexCount, unsigned fvf, unsigned stride);
	bool View_Cache_Current();
	bool Pack_Effect_Member(const Render::StaticMesh &mesh, const RetailFX::LayerMeshDraw &draw,
		const EffectGroup &group, const RetailFX::MeshEffectParams &params, Render::InstanceDraw &instance);
	bool Submit_Pair();
	EffectRecipe *Effect_Recipe(const RetailFX::LayerMeshDraw &draw, const RetailShader::FixedDrawState &fixed,
		const std::array<Render::TextureId, Render::MaxPixelTextures> &textures, unsigned maxAnisotropy);
	void Create_Instanced_Effect(EffectRecipe &recipe, const RetailFX::LayerMeshDraw &draw);
	bool Submit_Effect(PreparedEffect &prepared);
	void Flush_Instances();
	Render::ScissorRect Sorted_Coverage(const Render::InstanceDraw &draw, const SphereClass &bounds) const;
	bool Refuse(const char *reason, const std::string &detail = {});
	std::optional<Geometry> Resolve_Geometry(const DX8MeshDraw &draw, unsigned indexCount, unsigned stride);
	void Record_Audit(const DX8MeshDraw &draw, const Geometry &geometry, unsigned indexCount, unsigned stride);
	bool Draw_Sorted_Effect(const DX8MeshDraw &draw, const Geometry &geometry, unsigned indexCount, unsigned stride);
	bool Submit(const DX8MeshDraw &draw, const Geometry &geometry, unsigned indexCount, unsigned stride,
		Render::PipelineId pipeline, Render::UniformBinding vertexUniforms, Render::UniformBinding pixelUniforms,
		std::uint8_t stencilReference);
	const FixedInstanced &Fixed_Instanced(Render::PipelineId plain, const Render::PipelineDesc &desc,
		const RetailShader::FixedDrawState &fixed, unsigned fvf, bool skinned = false, bool storage = false);
	const Render::StaticMesh *Fixed_Static_Mesh(MeshModelClass &model, bool skinned, bool sorted);
	bool Append_Skin_Run(const DX8MeshDraw &draw, const Geometry &geometry, unsigned indexCount, unsigned stride,
		const FixedInstanced &instanced, Render::MeshRunDraw &run, const RetailShader::Constants &vertexConstants);
	Render::ShaderId Shader(Render::ShaderStage stage, std::uint64_t key, const RetailShader::CacheEntry &source,
		std::string &error);

	Render::Device &Device;
	W3DLayerBuffers &Buffers;
	W3DLayerTextures &Textures;
	const W3DLayerRenderCache &Cache;
	Render::BonePalettes &Palettes;
	const bool LiveDefaultMesh;
	const bool NativeWorld;
	Render::TargetFormats Targets;
	std::map<std::pair<std::uint32_t, bool>, Render::VertexLayoutId> EffectLayouts;
	std::map<std::uint32_t, Render::VertexLayoutId> GpuParticleLayouts;
	std::map<std::pair<Render::ShaderStage, std::uint64_t>, Render::ShaderId> Shaders;
	std::map<std::string, unsigned> Refusals;
	unsigned SortedInstanceMembers = 0, SortedInstanceDraws = 0;
	std::map<std::pair<unsigned, const char *>, unsigned> SkinFallbacks;
	std::unique_ptr<SortedProgram> SortProgram;
	Render::TextureId SortedWhite;
	std::vector<AuditRow> AuditRows;
	std::vector<PreparedEffect> EffectBatch;
	std::unordered_map<std::vector<std::uint32_t>, std::unique_ptr<EffectRecipe>, RecipeHash> Recipes;
	std::vector<std::uint32_t> RecipeKey;
	std::vector<std::uint64_t> GroupKey;
	Render::FirstSeenTable<std::vector<std::uint64_t>, EffectGroup, Render::WordHash> Groups;
	ViewCache ViewRegisters;
	std::vector<std::uint64_t> MemberEffectKey;
	Render::FirstSeenTable<std::vector<std::uint64_t>, MemberEffectRecipe, Render::WordHash> MemberEffectRecipes;
	std::vector<std::uint64_t> MemberFixedKey;
	Render::BlockIds FixedViews;
	Render::BlockIds FixedStates;
	std::vector<std::uint32_t> FixedStateScratch;
	std::uint64_t CachedFixedViewVersion = 0;
	std::uint64_t CachedFixedViewTargets = 0;
	std::uint32_t CachedFixedViewId = 0;
	std::uint64_t CachedFixedStateVersion = 0;
	std::uint32_t CachedFixedStateId = 0;
	bool CachedFixedStateValid = false;
	std::array<float, 16> CachedFixedProjection{};
	std::uint64_t CachedFixedProjectionStamp = 0;
	bool CachedFixedProjectionValid = false;
	Render::FirstSeenTable<std::vector<std::uint64_t>, FixedInstanceRecipe, Render::WordHash> MemberFixedRecipes;
	std::uint64_t NextUniformStamp = 0;
	unsigned MemberEffectDraws = 0, MemberEffectFallbacks = 0, MemberFixedDraws = 0;
	Render::MeshRuns Runs;
	Render::StaticMeshes SkinMeshes{Device};
	Render::InstanceBatches Instances;
	Render::InstanceBatches InstancePair;
	std::map<std::weak_ptr<const StaticGeometryLifetime>,
		std::pair<std::shared_ptr<const void>, const Render::StaticMesh *>, std::owner_less<>> FixedStaticMeshes;
	std::uint64_t FixedSweepGeneration = 0;
	std::vector<PairDraw> Pair;
	std::array<std::vector<std::uint8_t>, 2> UniformScratch;
	std::array<std::vector<float>, 2> InstanceScratch;
	std::unordered_map<std::uint64_t, FixedInstanced> FixedRuns;
	std::unordered_map<const void *, CachedTransientGeometry> CachedTransientBuffers;
	unsigned RecipeMisses = 0;
	unsigned AuditFrame = 0;
	unsigned Frame = 0;
	unsigned AuditLockFailures = 0;
	unsigned Submitted = 0;
	unsigned EffectSubmitted = 0;
	unsigned EffectShadowFallbacks = 0;
	unsigned DefaultMeshSubmitted = 0;
	unsigned DefaultMeshFallbacks = 0;
	unsigned DefaultMeshSortedSubmitted = 0;
	unsigned DefaultMeshSortedFallbacks = 0;
	unsigned FixedMeshSubmitted = 0;
	unsigned FixedSortedSubmitted = 0;
	unsigned FixedMeshFallbacks = 0;
	unsigned SortedRanges = 0;
	unsigned SortedTriangles = 0;
	unsigned SortedFixedSubmitted = 0;
	unsigned SortedEffectSubmitted = 0;
	unsigned SortedTrianglesSubmitted = 0;
	bool Audit = false;
	bool Reflection = false;
	bool Active = false;
	bool PreparingEffectBatch = false;
	bool SortProgramLoaded = false;
};
