#pragma once

#include "RenderDevice.h"

#include <array>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace Render
{

struct MeshRunRegisters
{
	std::uint32_t first = 0;
	std::uint32_t count = 0;
};

struct MeshRunState
{
	PipelineId pipeline;
	PipelineId instancedPipeline;
	std::array<TextureBinding, MaxPixelTextures> textures{};
	Viewport viewport;
	std::uint8_t stencilReference = 0;
	const char *label = nullptr;
};

bool Same_Mesh_Run_State(const MeshRunState &a, const MeshRunState &b);

struct MeshRunDraw
{
	MeshRunState state;
	std::span<const std::uint32_t> indices;
	std::span<const std::uint8_t> vertexUniforms;
	std::span<const std::uint8_t> pixelUniforms;
	std::span<const MeshRunRegisters> vertexInstanced;
	std::span<const MeshRunRegisters> pixelInstanced;
	std::span<const float> vertexInstance;
	std::span<const float> pixelInstance;
};

struct MeshRunGeometry
{
	VertexBufferBinding vertices;
	BufferId indices;
	std::uint32_t indexOffset = 0;
};

struct MeshRunShared
{
	VertexBufferBinding vertices;
	std::uint32_t stride = 0;
	std::uint32_t base = 0;
	std::uint32_t first = 0;
	std::uint32_t count = 0;
	std::span<const std::uint16_t> indices;
};

struct MeshRunLimits
{
	std::uint32_t vertexArenaBytes = 4u << 20;
	std::uint32_t indexArenaBytes = 1u << 20;
	std::uint32_t instanceArenaBytes = 1u << 20;
	std::uint32_t instanceBindingBytes = 16384;
	std::uint32_t instanceRunBytes = 16384;
	std::uint32_t maxInstances = 255;
};

struct MeshRunCounters
{
	std::uint32_t draws = 0;
	std::uint32_t runs = 0;
	std::uint32_t mergedDraws = 0;
	std::uint32_t single = 0;
	std::uint32_t foreign = 0;
	std::uint32_t failed = 0;
	std::uint32_t pairs = 0;
};

bool Pair_Order_Safe(const PipelineDesc &shadowed, const PipelineDesc &composite, bool alphaTested = false);

class MeshRuns
{
public:
	void Begin_Frame(Device &device, const MeshRunLimits &limits = {});
	std::span<std::uint8_t> Vertex_Target(std::uint32_t count, std::uint32_t stride);
	bool Append(const MeshRunDraw &draw);
	bool Append_Shared(const MeshRunDraw &draw, const MeshRunShared &shared);
	bool Append_Pair(const MeshRunDraw &shadowed, const MeshRunDraw &composite, bool mergeable);
	bool Submit(const MeshRunDraw &draw, const MeshRunGeometry &geometry);
	void Flush();
	MeshRunCounters Take_Counters();

private:
	struct Arena
	{
		TransientAllocation memory;
		std::uint32_t bytes = 0;
		std::uint32_t used = 0;

		bool Fits(std::uint32_t size) const { return memory && size <= bytes - used; }
		std::uint8_t *Cursor() const { return static_cast<std::uint8_t *>(memory.cpu) + used; }
	};

	struct Run
	{
		MeshRunState state;
		std::vector<std::uint8_t> vertexUniforms;
		std::vector<std::uint8_t> pixelUniforms;
		std::vector<float> vertexInstance;
		std::vector<float> pixelInstance;
		std::uint64_t sequence = 0;
		std::uint32_t stride = 0;
		std::uint32_t vertexStart = 0;
		std::uint32_t indexStart = 0;
		std::uint32_t instanceStart = 0;
		std::uint32_t vertices = 0;
		std::uint32_t indices = 0;
		std::uint32_t draws = 0;
		bool shared = false;
		bool paired = false;
		VertexBufferBinding binding;
		std::vector<std::uint32_t> pendingIndices;
		std::vector<std::pair<std::uint32_t, std::uint32_t>> vertexRanges;
		std::uint32_t lowest = 0;
		std::uint32_t highest = 0;
	};

	bool Renew(Arena &arena, BufferUsage usage, std::uint32_t bytes, std::uint32_t needed);
	bool Joins(const MeshRunDraw &draw, std::uint32_t stride) const;
	bool Joins_Pass(const Run &run, const MeshRunDraw &draw) const;
	bool Append_Arena(const MeshRunDraw &draw, const MeshRunDraw *composite);
	bool Joins_Shared(const MeshRunDraw &draw, const MeshRunShared &shared) const;
	void Start(Run &run, const MeshRunDraw &draw, std::uint32_t stride);
	static void Add_Instance(Run &run, const MeshRunDraw &draw);
	void Place_Shared();
	bool Draw(const Run &run, const MeshRunGeometry &geometry, std::uint32_t indexCount, bool instanced);
	bool Bind_Uniforms(ShaderStage stage, const std::vector<std::uint8_t> &bytes);
	bool Bind_Instance_Uniforms(ShaderStage stage, const std::vector<float> &values);

	Device *m_device = nullptr;
	MeshRunLimits m_limits;
	Arena m_vertices;
	Arena m_indices;
	Arena m_instances;
	Run m_run;
	Run m_composite;
	Run m_alone;
	MeshRunCounters m_counters;
	std::uint32_t m_targetCount = 0;
	std::uint32_t m_targetStride = 0;
};

}
