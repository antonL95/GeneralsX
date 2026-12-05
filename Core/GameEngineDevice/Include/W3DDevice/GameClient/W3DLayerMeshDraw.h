#pragma once

#include "W3DDevice/GameClient/RetailEffectDraw.h"
#include "WW3D2/RenderDevice.h"
#include "WW3D2/dx8wrapper.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

class W3DLayerBuffers;
class W3DLayerRenderCache;
class W3DLayerTextures;

namespace RetailShader
{
struct Translation;
}

class W3DLayerMeshDraw final : public DX8MeshDrawObserver, public RetailFX::LayerMeshObserver
{
public:
	W3DLayerMeshDraw(Render::Device &device, W3DLayerBuffers &buffers, W3DLayerTextures &textures,
		const W3DLayerRenderCache &cache);
	~W3DLayerMeshDraw();
	void Begin(const Render::TargetFormats &formats, unsigned frame, bool reflection = false);
	void End(unsigned frame);
	void Check_Readbacks();
	bool Wants_Picture() const { return Audit && !Reflection && Frame == AuditFrame; }
	void Mesh_Draw(const DX8MeshDraw &draw) override;
	bool Scene_Active() const override { return Active; }
	bool Effect_Scene_Active() const override { return Active; }
	bool Effect_Shadow_Ready(const void *texture) override;
	void Effect_Mesh_Draw(const RetailFX::LayerMeshDraw &draw) override;
	bool Wants_Sort_Snapshot() const override { return Active && Wants_Picture(); }

private:
	struct SortedProgram;
	struct Geometry
	{
		Render::VertexBufferBinding vertices;
		Render::BufferId indices;
		unsigned indexOffset = 0;
		unsigned firstIndex = 0;
		unsigned firstVertex = 0;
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

	void Refuse(const char *reason, const std::string &detail = {});
	std::optional<Geometry> Resolve_Geometry(const DX8MeshDraw &draw, unsigned indexCount, unsigned stride);
	void Record_Audit(const DX8MeshDraw &draw, const Geometry &geometry, unsigned indexCount, unsigned stride);
	void Draw_Sorted_Effect(const DX8MeshDraw &draw, const Geometry &geometry, unsigned indexCount, unsigned stride);
	void Submit(const DX8MeshDraw &draw, const Geometry &geometry, unsigned indexCount, unsigned stride,
		Render::PipelineId pipeline, Render::UniformBinding vertexUniforms, Render::UniformBinding pixelUniforms,
		std::uint8_t stencilReference);
	Render::ShaderId Shader(Render::ShaderStage stage, std::uint64_t key, const RetailShader::Translation &source,
		std::string &error);

	Render::Device &Device;
	W3DLayerBuffers &Buffers;
	W3DLayerTextures &Textures;
	const W3DLayerRenderCache &Cache;
	Render::TargetFormats Targets;
	std::map<std::uint32_t, Render::VertexLayoutId> EffectLayouts;
	std::map<std::pair<Render::ShaderStage, std::uint64_t>, Render::ShaderId> Shaders;
	std::map<std::string, unsigned> Refusals;
	std::unique_ptr<SortedProgram> SortProgram;
	Render::TextureId SortedWhite;
	std::vector<AuditRow> AuditRows;
	unsigned AuditFrame = 0;
	unsigned Frame = 0;
	unsigned AuditLockFailures = 0;
	unsigned Submitted = 0;
	unsigned EffectSubmitted = 0;
	unsigned EffectShadowFallbacks = 0;
	unsigned SortedRanges = 0;
	unsigned SortedTriangles = 0;
	unsigned SortedFixedSubmitted = 0;
	unsigned SortedEffectSubmitted = 0;
	unsigned SortedTrianglesSubmitted = 0;
	bool Audit = false;
	bool Reflection = false;
	bool Active = false;
	bool SortProgramLoaded = false;
};
