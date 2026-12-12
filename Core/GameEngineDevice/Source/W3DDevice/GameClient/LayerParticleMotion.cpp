#include "W3DDevice/GameClient/LayerParticleMotion.h"
#include "W3DDevice/GameClient/LayerBuiltinSpirv.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cstring>
#include <limits>
#include <thread>

namespace Render
{

LayerParticleMotion::~LayerParticleMotion()
{
	Reset();
}

bool LayerParticleMotion::Initialize(std::string &error)
{
	if (pipeline)
		return true;
	const auto words = RetailFX::BuiltinSpirv::ParticleMotionComp;
	const auto shader = device.Create_Shader({.stage = ShaderStage::Compute, .spirv = words.data(),
		.spirvWords = words.size(), .label = "particle motion"}, &error);
	if (!shader)
		return false;
	pipeline = device.Create_Compute_Pipeline(shader, &error);
	device.Release_Shader(shader);
	return static_cast<bool>(pipeline);
}

void LayerParticleMotion::Reset()
{
	if (storage)
		device.Release_Buffer(storage);
	storage = {};
	bytes = 0;
}

bool LayerParticleMotion::Reserve(std::uint32_t count)
{
	constexpr auto maximum = std::numeric_limits<std::uint32_t>::max() / sizeof(ParticleMotion::State);
	if (count <= bytes / sizeof(ParticleMotion::State))
		return true;
	if (count > maximum)
		return false;
	const auto capacity = count <= maximum / 2 ? std::bit_ceil(count) : count;
	const auto nextBytes = static_cast<std::uint32_t>(capacity * sizeof(ParticleMotion::State));
	const auto next = device.Create_Buffer({.usage = BufferUsage::Storage, .bytes = nextBytes, .label = "particle motion"});
	if (!next)
		return false;
	if (storage)
	{
		if (!device.Copy_Buffer(storage, next, bytes))
		{
			device.Release_Buffer(next);
			return false;
		}
		device.Release_Buffer(storage);
	}
	storage = next;
	bytes = nextBytes;
	return true;
}

bool LayerParticleMotion::Update(std::span<const ParticleMotion::Invocation> invocations,
	std::span<const ParticleMotion::Step> steps)
{
	if (invocations.empty())
		return true;
	std::uint32_t count = 0;
	for (const auto &invocation : invocations)
		count = std::max(count, invocation.range[0] + 1);
	if (!pipeline || !Reserve(count))
		return false;
	const ParticleMotion::Step unused;
	if (steps.empty())
		steps = std::span(&unused, 1);
	const auto entryBytes = static_cast<std::uint32_t>(invocations.size_bytes());
	const auto stepBytes = static_cast<std::uint32_t>(steps.size_bytes());
	const auto entries = device.Allocate_Transient(BufferUsage::Storage, entryBytes);
	const auto input = device.Allocate_Transient(BufferUsage::Storage, stepBytes);
	const std::array<std::uint32_t, 4> work{static_cast<std::uint32_t>(invocations.size()), 0, 0, 0};
	const auto uniforms = device.Allocate_Transient(BufferUsage::Uniform, sizeof(work));
	if (!entries || !input || !uniforms)
		return false;
	std::memcpy(entries.cpu, invocations.data(), entryBytes);
	std::memcpy(input.cpu, steps.data(), stepBytes);
	std::memcpy(uniforms.cpu, work.data(), sizeof(work));
	const std::array<StorageBinding, 3> bindings{Binding(),
		StorageBinding{entries.buffer, entries.offset, entryBytes}, StorageBinding{input.buffer, input.offset, stepBytes}};
	device.Dispatch(pipeline, bindings, {uniforms.buffer, uniforms.offset, sizeof(work)},
		(work[0] + ComputeThreadsPerGroup - 1) / ComputeThreadsPerGroup);
	return true;
}

bool LayerParticleMotion::Read(std::span<ParticleMotion::State> states)
{
	if (states.empty())
		return true;
	if (states.size_bytes() > bytes)
		return false;
	const auto size = static_cast<std::uint32_t>(states.size_bytes());
	const auto readback = device.Read_Buffer(storage, 0, size);
	if (!readback)
		return false;
	const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (!device.Readback_Ready(readback) && std::chrono::steady_clock::now() < end)
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	return device.Take_Readback(readback, states.data(), size);
}

}
