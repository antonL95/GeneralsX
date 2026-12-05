#pragma once

#include "WW3D2/RenderDevice.h"
#include "WW3D2/RenderPipelineCache.h"
#include "WW3D2/dx8wrapper.h"

#include <map>
#include <string>
#include <vector>

class W3DLayerBuffers;
class W3DLayerTextures;

namespace RetailShader
{
struct Translation;
}

class W3DLayerMeshDraw final : public DX8MeshDrawObserver
{
public:
	W3DLayerMeshDraw(Render::Device &device, W3DLayerBuffers &buffers, W3DLayerTextures &textures);
	~W3DLayerMeshDraw();
	void Begin(const Render::TargetFormats &formats, unsigned frame);
	void End(unsigned frame);
	void Check_Readbacks();
	bool Wants_Picture() const { return Audit && Frame == AuditFrame; }
	void Mesh_Draw(const DX8MeshDraw &draw) override;

private:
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
	void Record_Audit(const DX8MeshDraw &draw, const Render::VertexBufferBinding &vertices, Render::BufferId indices,
		unsigned firstIndex, unsigned indexCount, unsigned stride, unsigned firstVertex);
	Render::VertexLayoutId Layout(unsigned fvf);
	Render::ShaderId Shader(Render::ShaderStage stage, std::uint64_t key, const RetailShader::Translation &source,
		std::string &error);

	Render::Device &Device;
	W3DLayerBuffers &Buffers;
	W3DLayerTextures &Textures;
	Render::PipelineCache Pipelines;
	Render::TargetFormats Targets;
	std::map<unsigned, Render::VertexLayoutId> Layouts;
	std::map<std::pair<Render::ShaderStage, std::uint64_t>, Render::ShaderId> Shaders;
	std::map<std::string, unsigned> Refusals;
	std::vector<AuditRow> AuditRows;
	unsigned AuditFrame = 0;
	unsigned Frame = 0;
	unsigned AuditLockFailures = 0;
	unsigned Submitted = 0;
	bool Audit = false;
	bool Active = false;
};
