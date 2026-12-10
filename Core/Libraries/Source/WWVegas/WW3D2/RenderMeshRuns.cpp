#include "RenderMeshRuns.h"

#include <algorithm>
#include <cstring>

namespace Render
{
namespace
{
constexpr std::uint32_t RegisterBytes = 16;

bool Equal_Textures(const MeshRunState &a, const MeshRunState &b)
{
	return std::equal(a.textures.begin(), a.textures.end(), b.textures.begin(), [](const auto &x, const auto &y) {
		return x.texture.value == y.texture.value && x.sampler.value == y.sampler.value;
	});
}

bool Equal_State(const MeshRunState &a, const MeshRunState &b)
{
	return a.pipeline.value == b.pipeline.value && a.instancedPipeline.value == b.instancedPipeline.value &&
		a.stencilReference == b.stencilReference && a.viewport.x == b.viewport.x && a.viewport.y == b.viewport.y &&
		a.viewport.width == b.viewport.width && a.viewport.height == b.viewport.height &&
		a.viewport.minDepth == b.viewport.minDepth && a.viewport.maxDepth == b.viewport.maxDepth && Equal_Textures(a, b);
}

bool Equal_Shared(const std::vector<std::uint8_t> &a, std::span<const std::uint8_t> b,
	std::span<const MeshRunRegisters> instanced)
{
	if (a.size() != b.size())
		return false;
	std::size_t from = 0;
	for (const MeshRunRegisters &range : instanced)
	{
		const std::size_t first = std::min<std::size_t>(std::size_t(range.first) * RegisterBytes, a.size());
		if (first > from && std::memcmp(a.data() + from, b.data() + from, first - from) != 0)
			return false;
		from = std::min<std::size_t>(first + std::size_t(range.count) * RegisterBytes, a.size());
	}
	return from >= a.size() || std::memcmp(a.data() + from, b.data() + from, a.size() - from) == 0;
}

std::uint32_t Instance_Bytes(std::span<const float> vertex, std::span<const float> pixel)
{
	return static_cast<std::uint32_t>(std::max(vertex.size(), pixel.size()) * sizeof(float));
}
}

bool Pair_Order_Safe(const PipelineDesc &shadowed, const PipelineDesc &composite)
{
	const DepthStencilState &writes = shadowed.depthStencil;
	const DepthStencilState &tests = composite.depthStencil;
	for (std::uint32_t target = 0; target < shadowed.targets.colorCount; ++target)
		if (shadowed.blend[target].enabled)
			return false;
	return !shadowed.alphaToCoverage && writes.depthTest && writes.depthWrite &&
		(writes.depthCompare == CompareFunction::Less || writes.depthCompare == CompareFunction::LessEqual) &&
		tests.depthTest && !tests.depthWrite &&
		(tests.depthCompare == CompareFunction::Equal || tests.depthCompare == CompareFunction::LessEqual) &&
		!writes.stencilTest && !tests.stencilTest;
}

void MeshRuns::Begin_Frame(Device &device, const MeshRunLimits &limits)
{
	m_device = &device;
	m_limits = limits;
	m_vertices = {};
	m_indices = {};
	m_instances = {};
	m_run = {};
	m_targetCount = 0;
}

bool MeshRuns::Renew(Arena &arena, BufferUsage usage, std::uint32_t bytes, std::uint32_t needed)
{
	Flush();
	arena = {};
	if (needed > bytes)
		return false;
	arena.memory = m_device->Allocate_Transient(usage, bytes);
	arena.bytes = bytes;
	return static_cast<bool>(arena.memory);
}

std::span<std::uint8_t> MeshRuns::Vertex_Target(std::uint32_t count, std::uint32_t stride)
{
	m_targetCount = 0;
	const std::uint64_t needed = std::uint64_t(count) * stride;
	if (!m_device || !needed || needed > m_limits.vertexArenaBytes)
		return {};
	const std::uint32_t bytes = static_cast<std::uint32_t>(needed);
	if (!m_vertices.Fits(bytes) && !Renew(m_vertices, BufferUsage::Vertex, m_limits.vertexArenaBytes, bytes))
		return {};
	m_targetCount = count;
	m_targetStride = stride;
	return {m_vertices.Cursor(), bytes};
}

bool MeshRuns::Joins_Pass(const Run &run, const MeshRunDraw &draw) const
{
	const std::uint32_t instanceBytes = Instance_Bytes(draw.vertexInstance, draw.pixelInstance);
	if (!Equal_State(run.state, draw.state))
		return false;
	if (instanceBytes && (!draw.state.instancedPipeline ||
			std::uint64_t(m_run.draws + 1) * instanceBytes > m_limits.instanceRunBytes))
		return false;
	return Equal_Shared(run.vertexUniforms, draw.vertexUniforms, draw.vertexInstanced) &&
		Equal_Shared(run.pixelUniforms, draw.pixelUniforms, draw.pixelInstanced);
}

bool MeshRuns::Joins(const MeshRunDraw &draw, std::uint32_t stride) const
{
	return m_run.draws < m_limits.maxInstances && m_run.stride == stride && Joins_Pass(m_run, draw);
}

void MeshRuns::Start(Run &run, const MeshRunDraw &draw, std::uint32_t stride)
{
	run.state = draw.state;
	run.vertexUniforms.assign(draw.vertexUniforms.begin(), draw.vertexUniforms.end());
	run.pixelUniforms.assign(draw.pixelUniforms.begin(), draw.pixelUniforms.end());
	run.sequence = m_device->Draw_Sequence();
	run.stride = stride;
}

void MeshRuns::Add_Instance(Run &run, const MeshRunDraw &draw)
{
	run.vertexInstance.insert(run.vertexInstance.end(), draw.vertexInstance.begin(), draw.vertexInstance.end());
	run.pixelInstance.insert(run.pixelInstance.end(), draw.pixelInstance.begin(), draw.pixelInstance.end());
}

bool MeshRuns::Append(const MeshRunDraw &draw)
{
	return Append_Arena(draw, nullptr);
}

bool MeshRuns::Append_Pair(const MeshRunDraw &shadowed, const MeshRunDraw &composite, bool mergeable)
{
	if (!mergeable)
		Flush();
	if (!Append_Arena(shadowed, &composite))
		return false;
	if (!mergeable)
		Flush();
	return true;
}

bool MeshRuns::Append_Arena(const MeshRunDraw &draw, const MeshRunDraw *composite)
{
	const std::uint32_t count = m_targetCount;
	if (!count || draw.indices.empty())
		return false;
	if (m_run.draws && m_run.shared)
		Flush();
	const std::uint64_t indexBytes = draw.indices.size_bytes();
	const std::uint64_t instanceBytes = std::uint64_t(count) * 4;
	if (indexBytes > m_limits.indexArenaBytes || instanceBytes > m_limits.instanceArenaBytes)
		return false;
	if (!m_indices.Fits(static_cast<std::uint32_t>(indexBytes)) && !Renew(m_indices, BufferUsage::Index,
			m_limits.indexArenaBytes, static_cast<std::uint32_t>(indexBytes)))
		return false;
	if (!m_instances.Fits(static_cast<std::uint32_t>(instanceBytes)) && !Renew(m_instances, BufferUsage::Vertex,
			m_limits.instanceArenaBytes, static_cast<std::uint32_t>(instanceBytes)))
		return false;
	if (m_run.draws && (m_run.paired != (composite != nullptr) || !Joins(draw, m_targetStride) ||
			(composite && !Joins_Pass(m_composite, *composite))))
		Flush();
	if (!m_run.draws)
	{
		Start(m_run, draw, m_targetStride);
		if (composite)
			Start(m_composite, *composite, m_targetStride);
		m_run.shared = false;
		m_run.paired = composite != nullptr;
		m_run.vertexStart = m_vertices.used;
		m_run.indexStart = m_indices.used;
		m_run.instanceStart = m_instances.used;
	}
	std::uint8_t *indices = m_indices.Cursor();
	for (const std::uint32_t index : draw.indices)
	{
		const std::uint32_t rebased = index + m_run.vertices;
		std::memcpy(indices, &rebased, sizeof(rebased));
		indices += sizeof(rebased);
	}
	std::uint8_t *instances = m_instances.Cursor();
	const std::uint8_t instance[4] = {static_cast<std::uint8_t>(m_run.draws), 0, 0, 0};
	for (std::uint32_t vertex = 0; vertex < count; ++vertex)
		std::memcpy(instances + vertex * 4, instance, sizeof(instance));
	m_vertices.used += count * m_targetStride;
	m_indices.used += static_cast<std::uint32_t>(indexBytes);
	m_instances.used += static_cast<std::uint32_t>(instanceBytes);
	m_run.vertices += count;
	m_run.indices += static_cast<std::uint32_t>(draw.indices.size());
	Add_Instance(m_run, draw);
	++m_run.draws;
	++m_counters.draws;
	if (composite)
	{
		Add_Instance(m_composite, *composite);
		++m_counters.draws;
		++m_counters.pairs;
	}
	m_targetCount = 0;
	return true;
}

bool MeshRuns::Joins_Shared(const MeshRunDraw &draw, const MeshRunShared &shared) const
{
	if (!Joins(draw, shared.stride) || m_run.binding.buffer.value != shared.vertices.buffer.value ||
		m_run.binding.offset != shared.vertices.offset)
		return false;
	const std::uint32_t first = shared.base + shared.first;
	for (const auto &[taken, count] : m_run.vertexRanges)
		if (first < taken + count && taken < first + shared.count)
			return false;
	const std::uint64_t indexBytes = (m_run.pendingIndices.size() + shared.indices.size()) * sizeof(std::uint32_t);
	const std::uint64_t instanceBytes =
		std::uint64_t(std::max(m_run.highest, first + shared.count) - std::min(m_run.lowest, first)) * 4;
	return indexBytes <= m_indices.bytes - m_indices.used && instanceBytes <= m_instances.bytes - m_instances.used;
}

bool MeshRuns::Append_Shared(const MeshRunDraw &draw, const MeshRunShared &shared)
{
	if (!m_device || !shared.count || !shared.stride || shared.indices.empty())
		return false;
	if (m_run.draws && (!m_run.shared || !Joins_Shared(draw, shared)))
		Flush();
	const std::uint32_t first = shared.base + shared.first;
	if (!m_run.draws)
	{
		const std::uint64_t indexBytes = shared.indices.size() * sizeof(std::uint32_t);
		const std::uint64_t instanceBytes = std::uint64_t(shared.count) * 4;
		if (indexBytes > m_limits.indexArenaBytes || instanceBytes > m_limits.instanceArenaBytes)
			return false;
		if (!m_indices.Fits(static_cast<std::uint32_t>(indexBytes)) && !Renew(m_indices, BufferUsage::Index,
				m_limits.indexArenaBytes, static_cast<std::uint32_t>(indexBytes)))
			return false;
		if (!m_instances.Fits(static_cast<std::uint32_t>(instanceBytes)) && !Renew(m_instances, BufferUsage::Vertex,
				m_limits.instanceArenaBytes, static_cast<std::uint32_t>(instanceBytes)))
			return false;
		Start(m_run, draw, shared.stride);
		m_run.shared = true;
		m_run.paired = false;
		m_run.binding = shared.vertices;
		m_run.lowest = first;
		m_run.highest = first + shared.count;
	}
	for (const std::uint16_t index : shared.indices)
		m_run.pendingIndices.push_back(shared.base + index);
	m_run.vertexRanges.emplace_back(first, shared.count);
	m_run.lowest = std::min(m_run.lowest, first);
	m_run.highest = std::max(m_run.highest, first + shared.count);
	Add_Instance(m_run, draw);
	++m_run.draws;
	++m_counters.draws;
	return true;
}

void MeshRuns::Place_Shared()
{
	m_run.indexStart = m_indices.used;
	m_run.indices = static_cast<std::uint32_t>(m_run.pendingIndices.size());
	std::uint8_t *indices = m_indices.Cursor();
	for (const std::uint32_t index : m_run.pendingIndices)
	{
		const std::uint32_t rebased = index - m_run.lowest;
		std::memcpy(indices, &rebased, sizeof(rebased));
		indices += sizeof(rebased);
	}
	m_run.instanceStart = m_instances.used;
	const std::uint32_t instanceBytes = (m_run.highest - m_run.lowest) * 4;
	std::memset(m_instances.Cursor(), 0, instanceBytes);
	std::uint8_t slot = 0;
	for (const auto &[first, count] : m_run.vertexRanges)
	{
		for (std::uint32_t vertex = first - m_run.lowest; vertex < first - m_run.lowest + count; ++vertex)
			m_instances.Cursor()[vertex * 4] = slot;
		++slot;
	}
	m_indices.used += m_run.indices * static_cast<std::uint32_t>(sizeof(std::uint32_t));
	m_instances.used += instanceBytes;
}

bool MeshRuns::Bind_Uniforms(ShaderStage stage, const std::vector<std::uint8_t> &bytes)
{
	if (bytes.empty())
		return true;
	const std::uint32_t size = static_cast<std::uint32_t>(bytes.size());
	const auto allocation = m_device->Allocate_Transient(BufferUsage::Uniform, size);
	if (!allocation)
		return false;
	std::memcpy(allocation.cpu, bytes.data(), size);
	m_device->Set_Uniforms(stage, {allocation.buffer, allocation.offset, size});
	return true;
}

bool MeshRuns::Bind_Instance_Uniforms(ShaderStage stage, const std::vector<float> &values)
{
	if (values.empty())
		return true;
	const auto allocation = m_device->Allocate_Transient(BufferUsage::Uniform, m_limits.instanceBindingBytes);
	if (!allocation)
		return false;
	std::memcpy(allocation.cpu, values.data(), values.size() * sizeof(float));
	m_device->Set_Instance_Uniforms(stage, {allocation.buffer, allocation.offset, m_limits.instanceBindingBytes});
	return true;
}

bool MeshRuns::Draw(const Run &run, const MeshRunGeometry &geometry, std::uint32_t indexCount, bool instanced)
{
	const MeshRunState &state = run.state;
	const bool bound = instanced && Instance_Bytes(run.vertexInstance, run.pixelInstance) != 0;
	m_device->Push_Label(state.label ? state.label : "mesh run");
	m_device->Set_Pipeline(bound ? state.instancedPipeline : state.pipeline);
	m_device->Set_Viewport(state.viewport);
	m_device->Set_Scissor({static_cast<int>(state.viewport.x), static_cast<int>(state.viewport.y),
		static_cast<std::uint32_t>(state.viewport.width), static_cast<std::uint32_t>(state.viewport.height)});
	m_device->Set_Depth_Bias({});
	m_device->Set_Stencil_Reference(state.stencilReference);
	std::array<VertexBufferBinding, 2> vertices{geometry.vertices,
		{m_instances.memory.buffer, m_instances.memory.offset + run.instanceStart}};
	m_device->Set_Vertex_Buffers(0, vertices.data(), bound ? 2 : 1);
	m_device->Set_Index_Buffer(geometry.indices, geometry.indexOffset, IndexFormat::UInt32);
	const bool drawn = m_device->Set_Textures(ShaderStage::Pixel, 0, state.textures.data(),
			static_cast<std::uint32_t>(state.textures.size())) &&
		Bind_Uniforms(ShaderStage::Vertex, run.vertexUniforms) && Bind_Uniforms(ShaderStage::Pixel, run.pixelUniforms) &&
		(!bound || (Bind_Instance_Uniforms(ShaderStage::Vertex, run.vertexInstance) &&
			Bind_Instance_Uniforms(ShaderStage::Pixel, run.pixelInstance))) &&
		m_device->Try_Draw_Indexed({indexCount});
	m_device->Pop_Label();
	return drawn;
}

bool MeshRuns::Submit(const MeshRunDraw &draw, const MeshRunGeometry &geometry)
{
	Flush();
	if (!m_device || draw.indices.empty())
		return false;
	m_alone.state = draw.state;
	m_alone.vertexUniforms.assign(draw.vertexUniforms.begin(), draw.vertexUniforms.end());
	m_alone.pixelUniforms.assign(draw.pixelUniforms.begin(), draw.pixelUniforms.end());
	if (!Draw(m_alone, geometry, static_cast<std::uint32_t>(draw.indices.size()), false))
		return false;
	++m_counters.draws;
	++m_counters.single;
	return true;
}

void MeshRuns::Flush()
{
	if (!m_run.draws)
		return;
	const bool merged = m_run.draws > 1;
	if (m_device->Draw_Sequence() != m_run.sequence)
		++m_counters.foreign;
	if (m_run.shared)
		Place_Shared();
	const VertexBufferBinding vertices = m_run.shared ?
		VertexBufferBinding{m_run.binding.buffer, m_run.binding.offset + m_run.lowest * m_run.stride} :
		VertexBufferBinding{m_vertices.memory.buffer, m_vertices.memory.offset + m_run.vertexStart};
	const MeshRunGeometry geometry{vertices, m_indices.memory.buffer, m_indices.memory.offset + m_run.indexStart};
	const std::uint32_t passes = m_run.paired ? 2 : 1;
	if (!Draw(m_run, geometry, m_run.indices, merged))
		++m_counters.failed;
	if (m_run.paired)
	{
		m_composite.instanceStart = m_run.instanceStart;
		if (!Draw(m_composite, geometry, m_run.indices, merged))
			++m_counters.failed;
	}
	if (merged)
	{
		m_counters.runs += passes;
		m_counters.mergedDraws += passes * m_run.draws;
	}
	else
		m_counters.single += passes;
	m_composite.vertexInstance.clear();
	m_composite.pixelInstance.clear();
	m_run.vertexInstance.clear();
	m_run.pixelInstance.clear();
	m_run.pendingIndices.clear();
	m_run.vertexRanges.clear();
	m_run.vertices = m_run.indices = m_run.draws = 0;
}

MeshRunCounters MeshRuns::Take_Counters()
{
	const MeshRunCounters taken = m_counters;
	m_counters = {};
	return taken;
}
}
