#pragma once

#include "RenderDevice.h"
#include "RetailShader/EffectState.h"
#include "RetailShader/Translator.h"

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <utility>

namespace ShaderTrial
{

struct DeviceCounts
{
	unsigned shaders = 0;
	unsigned pipelines = 0;
	unsigned fixedKeys = 0;
	unsigned failures = 0;
};

class DeviceCheck
{
public:
	bool open(std::string &error);
	bool shader(const RetailShader::Translation &translation, const std::string &label, Render::ShaderId *id = nullptr);
	void effect(const std::filesystem::path &file);
	void fixedCaptures(const std::filesystem::path &folder);
	bool missingInputDraw();
	const DeviceCounts &counts() const { return m_counts; }

private:
	void fail(const std::string &label, const std::string &stage, const std::string &message);
	bool pipeline(const RetailShader::Translation &vertex, Render::ShaderId vertexId, Render::ShaderId pixelId,
		const RetailShader::PassState &state, bool positionOnly, const std::string &label);

	std::unique_ptr<Render::Device> m_device;
	std::map<std::pair<std::uint64_t, bool>, Render::ShaderId> m_shaders;
	DeviceCounts m_counts;
};

}
