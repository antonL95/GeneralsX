#include "Analysis.h"

#include <algorithm>
#include <stdexcept>
#include <string>

namespace RetailShader
{
namespace
{

std::string text(uint32_t value)
{
	return std::to_string(value);
}

TextureKind kindFromDeclaration(uint32_t samplerType)
{
	switch (samplerType)
	{
		case 2: return TextureKind::Texture2D;
		case 3: return TextureKind::Cube;
		case 4: return TextureKind::Volume;
	}
	throw std::runtime_error("unsupported sampler type " + text(samplerType));
}

uint32_t d3d8InputUsage(uint32_t reg, uint32_t &index)
{
	static const uint32_t usages[] = {UsagePosition, UsageBlendWeight, UsageBlendIndices, UsageNormal, UsagePointSize,
		UsageColor, UsageColor};
	index = 0;
	if (reg < 5)
		return usages[reg];
	if (reg < 7)
	{
		index = reg - 5;
		return UsageColor;
	}
	index = reg - 7;
	return UsageTexcoord;
}

}

void Analysis::collect()
{
	m_interface.pixel = m_shader.pixel;
	m_interface.major = m_shader.major;
	m_interface.minor = m_shader.minor;
	for (const auto &instruction : m_shader.code)
	{
		switch (instruction.opcode)
		{
			case OpDef: m_floatDefs[instruction.destination.index] = instruction.literal; break;
			case OpDefi: m_intDefs[instruction.destination.index] = instruction.literal; break;
			case OpDefb: m_boolDefs[instruction.destination.index] = instruction.literal[0] != 0; break;
			case OpDcl: declare(instruction); break;
			case OpCall: case OpCallnz: case OpLabel: case OpRet:
				throw std::runtime_error("subroutines are not supported");
			default: break;
		}
		if (instruction.hasDestination && instruction.opcode != OpDcl && instruction.opcode != OpDef &&
			instruction.opcode != OpDefi && instruction.opcode != OpDefb)
			noteDestination(instruction);
		for (const auto &source : instruction.sources)
			noteSource(source);
		noteMatrixRows(instruction);
		if (legacyPixel())
			noteLegacyTexture(instruction);
		if (m_shader.pixel && m_shader.major >= 2 && (instruction.opcode == OpTex || instruction.opcode == OpTexldl ||
			instruction.opcode == OpTexldd))
			if (instruction.sources.size() >= 2 && !m_samplers.count(instruction.sources[1].index))
				throw std::runtime_error("texture sampled through an undeclared sampler");
	}
	if (legacyPixel())
		m_temps = std::max(m_temps, 1u);
	for (const auto &[slot, kind] : m_samplers)
		m_interface.textures.push_back({slot, kind, !m_shader.pixel});
	for (const auto &[reg, slot] : m_inputs)
		m_interface.inputs.push_back({reg, slot.usage, slot.index, m_shader.major >= 2 || m_declaredInputs});
	for (const auto &[location, slot] : m_varyings)
		m_interface.varyings.push_back({location, slot.usage, slot.index});
	selectInstanceRegisters();
}

void Analysis::noteMatrixRows(const Instruction &instruction)
{
	uint32_t rows = 0;
	switch (instruction.opcode)
	{
		case OpM4x4: case OpM3x4: rows = 4; break;
		case OpM4x3: case OpM3x3: rows = 3; break;
		case OpM3x2: rows = 2; break;
		default: return;
	}
	Source row = instruction.sources.at(1);
	for (uint32_t i = 1; i < rows; ++i)
	{
		++row.index;
		noteSource(row);
	}
}

void Analysis::selectInstanceRegisters()
{
	const InstanceRegisters &requested = m_options.instance;
	if (!requested.requested())
		return;
	if (!m_shader.pixel && requested.skinned)
	{
		for (unsigned reg = skinFirstLocation; reg < skinFirstLocation + skinLocationCount; ++reg)
		{
			if (!m_inputs.count(reg))
				continue;
			m_interface.instanceRefusal = "the program declares or reads v" + std::to_string(reg);
			return;
		}
		m_interface.skinned = true;
	}
	m_interface.instanceStorage = requested.storage || m_interface.skinned;
	if (!m_shader.pixel && !m_interface.instanceStorage && m_inputs.count(instanceIndexLocation))
	{
		m_interface.instanceRefusal = "the program declares v15";
		return;
	}
	if (requested.floats.any() && (m_relativeBases & ~requested.floats).any())
		m_interface.instanceRefusal = "the program reads constants through relative addressing outside the instanced set";
	else
	{
		std::bitset<floatConstantCount> reads = m_floatReads;
		for (uint32_t base = 0; base < floatConstantCount; ++base)
			if (m_relativeBases.test(base) && requested.floats.test(base))
			{
				for (uint32_t reg = base; reg < floatConstantCount && requested.floats.test(reg); ++reg)
					reads.set(reg);
				for (uint32_t reg = base; requested.floats.test(reg); --reg)
				{
					reads.set(reg);
					if (!reg)
						break;
				}
			}
		m_interface.instanceRegisters = requested.floats & reads;
		for (const auto &[reg, value] : m_floatDefs)
			if (reg < floatConstantCount)
				m_interface.instanceRegisters.reset(reg);
		m_interface.instanceSlots = static_cast<uint32_t>(m_interface.instanceRegisters.count());
	}
	m_interface.instanceIndex = m_interface.instanceRecordSlots() != 0 || (!m_shader.pixel && requested.forwardIndex);
}

void Analysis::declare(const Instruction &instruction)
{
	const auto &destination = instruction.destination;
	if (destination.type == RegSampler)
	{
		m_samplers[destination.index] = kindFromDeclaration(instruction.samplerType);
		return;
	}
	if (!m_shader.pixel)
	{
		if (destination.type == RegInput)
		{
			m_inputs[destination.index] = {instruction.usage, instruction.usageIndex};
			m_declaredInputs = true;
		}
		else if (destination.type == RegOutput && m_shader.major >= 3)
			m_outputs[destination.index] = {instruction.usage, instruction.usageIndex};
		return;
	}
	if (destination.type == RegInput)
	{
		if (m_shader.major >= 3)
			m_pixelInputs[destination.index] = {instruction.usage, instruction.usageIndex};
		else
			m_pixelInputs[destination.index] = {UsageColor, destination.index};
	}
	else if (destination.type == RegTexture)
		m_pixelTexcoords.insert(destination.index);
	else if (destination.type == RegMisc)
		m_misc.insert(destination.index);
}

void Analysis::noteDestination(const Instruction &instruction)
{
	const auto &destination = instruction.destination;
	if (destination.type == RegTemp)
		m_temps = std::max(m_temps, destination.index + 1);
	if (destination.type == RegColorOut)
	{
		if (destination.index > 3)
			throw std::runtime_error("colour output out of range");
		m_colorOutputs.insert(destination.index);
	}
	if (destination.type == RegDepthOut)
		m_interface.writesDepth = true;
	if (destination.type == RegPredicate)
		m_predicate = true;
	if (destination.type == RegAddress && !m_shader.pixel)
		m_address = true;
	if (!m_shader.pixel && m_shader.major < 3)
	{
		if (destination.type == RegTexcoordOut)
			m_varyings[varyingTexcoord + destination.index] = {UsageTexcoord, destination.index};
		else if (destination.type == RegAttrOut)
			m_varyings[varyingColor + destination.index] = {UsageColor, destination.index};
		else if (destination.type == RegRasterOut && destination.index == 1)
			m_varyings[varyingFog] = {UsageFog, 0};
	}
	if (legacyTextureRegisters() && destination.type == RegTexture)
		m_textureRegisters.insert(destination.index);
}

void Analysis::noteSource(const Source &source)
{
	switch (source.type)
	{
		case RegTemp: m_temps = std::max(m_temps, source.index + 1); break;
		case RegConst:
			if (source.index < floatConstantCount)
				m_floatReads.set(source.index);
			m_interface.floatConstantsUsed = std::max(m_interface.floatConstantsUsed, source.index + 1);
			if (source.relative)
			{
				m_interface.relativeConstants = true;
				if (source.index < floatConstantCount)
					m_relativeBases.set(source.index);
				m_interface.floatConstantsUsed = m_shader.pixel ? pixelFloatConstantCount : floatConstantCount;
			}
			break;
		case RegConstInt: m_interface.intConstantsUsed = std::max(m_interface.intConstantsUsed, source.index + 1); break;
		case RegConstBool: m_interface.boolConstantsUsed = std::max(m_interface.boolConstantsUsed, source.index + 1); break;
		case RegInput:
			if (!m_shader.pixel && !m_inputs.count(source.index))
			{
				if (m_shader.major >= 2)
					throw std::runtime_error("vertex input read without declaration");
				uint32_t index = 0;
				const uint32_t usage = d3d8InputUsage(source.index, index);
				m_inputs[source.index] = {usage, index};
			}
			if (m_shader.pixel && m_shader.major < 3)
				m_pixelInputs[source.index] = {UsageColor, source.index};
			break;
		case RegTexture:
			if (m_shader.pixel && !legacyTextureRegisters())
				m_pixelTexcoords.insert(source.index);
			break;
		case RegMisc:
			if (m_shader.pixel)
				m_misc.insert(source.index);
			break;
		case RegPredicate: m_predicate = true; break;
	}
	if (source.relative && source.relativeType == RegAddress && !m_shader.pixel)
		m_address = true;
}

void Analysis::noteLegacyTexture(const Instruction &instruction)
{
	switch (instruction.opcode)
	{
		case OpTex:
			if (m_shader.minor < 4)
			{
				addLegacySampler(instruction.destination.index);
				m_legacyCoordinates.insert(instruction.destination.index);
			}
			else
			{
				addLegacySampler(instruction.destination.index);
				if (instruction.sources.at(0).type == RegTexture)
					m_pixelTexcoords.insert(instruction.sources[0].index);
			}
			break;
		case OpTexcoord:
			if (m_shader.minor < 4)
				m_legacyCoordinates.insert(instruction.destination.index);
			else if (instruction.sources.at(0).type == RegTexture)
				m_pixelTexcoords.insert(instruction.sources[0].index);
			break;
		case OpTexbem: case OpTexbeml:
			addLegacySampler(instruction.destination.index);
			m_legacyCoordinates.insert(instruction.destination.index);
			m_interface.usesBumpMatrices = true;
			break;
		case OpBem:
			m_interface.usesBumpMatrices = true;
			break;
		case OpTexkill:
			if (m_shader.minor < 4)
				m_legacyCoordinates.insert(instruction.destination.index);
			break;
		case OpTexreg2ar: case OpTexreg2gb: case OpTexreg2rgb: case OpTexm3x2pad: case OpTexm3x2tex:
		case OpTexm3x3pad: case OpTexm3x3tex: case OpTexm3x3spec: case OpTexm3x3vspec: case OpTexdp3tex:
		case OpTexm3x2depth: case OpTexdp3: case OpTexm3x3: case OpTexdepth: case OpPhase:
			throw std::runtime_error(std::string("unsupported legacy texture instruction ") + opcodeName(instruction.opcode));
		default:
			break;
	}
}

void Analysis::addLegacySampler(uint32_t slot)
{
	if (slot >= textureSlotCount)
		throw std::runtime_error("texture stage out of range");
	m_samplers[slot] = m_options.textureKinds[slot];
}

}
