#pragma once

#include "RetailShader/SpirvBuilder.h"
#include "RetailShader/Translator.h"

#include <array>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace RetailShader::SpirvWriting
{

using namespace Spirv;

class Unsupported : public std::runtime_error
{
public:
	explicit Unsupported(const std::string &what) : std::runtime_error("own SPIR-V writer does not cover " + what) {}
};

class WriterBase
{
protected:
	void types()
	{
		m_float = m_module.typeFloat();
		m_int = m_module.typeInt();
		m_uint = m_module.typeUint();
		m_bool = m_module.typeBool();
		m_vec4 = m_module.typeVector(m_float, 4);
		m_ivec4 = m_module.typeVector(m_int, 4);
		m_bvec4 = m_module.typeVector(m_bool, 4);
		m_functionVec4 = m_module.typePointer(StorageClass::Function, m_vec4);
		m_functionFloat = m_module.typePointer(StorageClass::Function, m_float);
		m_functionIvec4 = m_module.typePointer(StorageClass::Function, m_ivec4);
	}

	Id floatConstant(float value) { return m_module.constantFloat(value); }
	Id intConstant(int32_t value) { return m_module.constantInt(value); }

	Id splatConstant(float value)
	{
		const Id part = floatConstant(value);
		return m_module.constantComposite(m_vec4, {part, part, part, part});
	}

	Id splat(Id scalar) { return m_module.op(Op::CompositeConstruct, m_vec4, {scalar, scalar, scalar, scalar}); }
	Id component(Id vector, uint32_t index, Id type = 0)
	{
		return m_module.op(Op::CompositeExtract, type ? type : m_float, {vector, index});
	}
	Id load(Id pointer, Id type) { return m_module.op(Op::Load, type, {pointer}); }
	void store(Id pointer, Id value) { m_module.opVoid(Op::Store, {pointer, value}); }
	Id ext(Glsl450 instruction, Id type, const std::vector<uint32_t> &operands)
	{
		return m_module.ext(type, instruction, operands);
	}
	Id vec4(Id x, Id y, Id z, Id w) { return m_module.op(Op::CompositeConstruct, m_vec4, {x, y, z, w}); }

	void uniformBlock(bool pixel, uint32_t floats, uint32_t ints, bool clip)
	{
		std::vector<Id> members;
		std::vector<uint32_t> offsets;
		uint32_t offset = 0;
		const auto addArray = [&](Id element, uint32_t length) {
			const Id type = m_module.typeArray(element, length);
			if (m_strided.insert(type).second)
				m_module.decorate(type, Decoration::ArrayStride, {uniformRegisterBytes});
			members.push_back(type);
			offsets.push_back(offset);
			offset += length * uniformRegisterBytes;
		};
		if (floats)
		{
			m_memberC = static_cast<uint32_t>(members.size());
			addArray(m_vec4, floats);
		}
		if (ints)
		{
			m_memberI = static_cast<uint32_t>(members.size());
			addArray(m_ivec4, ints);
		}
		m_memberB = static_cast<uint32_t>(members.size());
		members.push_back(m_uint);
		m_memberFixed = static_cast<uint32_t>(members.size());
		offsets.push_back(offset);
		offset += uniformBoolBytes;
		for (unsigned i = 0; i < 3; ++i)
		{
			members.push_back(m_vec4);
			offsets.push_back(offset);
			offset += uniformRegisterBytes;
		}
		m_memberBumpMatrix = static_cast<uint32_t>(members.size());
		addArray(m_vec4, bumpStageCount);
		m_memberBumpLuminance = static_cast<uint32_t>(members.size());
		addArray(m_vec4, bumpStageCount);
		if (clip)
		{
			m_memberClip = static_cast<uint32_t>(members.size());
			addArray(m_vec4, clipPlaneSlots);
		}
		const Id block = m_module.typeStruct(members);
		m_module.decorate(block, Decoration::Block);
		for (uint32_t i = 0; i < members.size(); ++i)
			m_module.memberDecorate(block, i, Decoration::Offset, {offsets[i]});
		m_uniform = m_module.globalVariable(m_module.typePointer(StorageClass::Uniform, block), StorageClass::Uniform);
		m_module.decorate(m_uniform, Decoration::DescriptorSet, {0});
		m_module.decorate(m_uniform, Decoration::Binding,
			{pixel ? glslPixelConstantBinding : glslVertexConstantBinding});
		m_uniformVec4 = m_module.typePointer(StorageClass::Uniform, m_vec4);
	}

	void instanceBlock(bool pixel, uint32_t registers)
	{
		const Id type = m_module.typeArray(m_vec4, registers);
		if (m_strided.insert(type).second)
			m_module.decorate(type, Decoration::ArrayStride, {uniformRegisterBytes});
		const Id block = m_module.typeStruct({type});
		m_module.decorate(block, Decoration::Block);
		m_module.memberDecorate(block, 0, Decoration::Offset, {0});
		m_instance = m_module.globalVariable(m_module.typePointer(StorageClass::Uniform, block), StorageClass::Uniform);
		m_module.decorate(m_instance, Decoration::DescriptorSet, {0});
		m_module.decorate(m_instance, Decoration::Binding,
			{pixel ? glslPixelInstanceBinding : glslVertexInstanceBinding});
		m_uniformVec4 = m_module.typePointer(StorageClass::Uniform, m_vec4);
	}

	Id instanceRegister(Id instance, uint32_t slots, uint32_t slot)
	{
		const Id first = m_module.op(Op::IMul, m_uint, {instance, m_module.constantUint(slots)});
		const Id index = m_module.op(Op::IAdd, m_uint, {first, m_module.constantUint(slot)});
		return load(m_module.op(Op::AccessChain, m_uniformVec4, {m_instance, intConstant(0), index}), m_vec4);
	}

	Id uniformRegister(uint32_t member, Id index)
	{
		return load(m_module.op(Op::AccessChain, m_uniformVec4, {m_uniform, intConstant(static_cast<int32_t>(member)), index}),
			m_vec4);
	}

	Id fixedRegister(uint32_t offset)
	{
		return load(m_module.op(Op::AccessChain, m_uniformVec4,
			{m_uniform, intConstant(static_cast<int32_t>(m_memberFixed + offset))}), m_vec4);
	}

	void discardWhen(Id condition)
	{
		const Id taken = m_module.newId(), next = m_module.newId();
		m_module.selection(condition, taken, next, next);
		m_module.label(taken);
		m_module.opVoid(Op::Kill);
		m_module.label(next);
	}

	void returnWhen(Id condition, Id value)
	{
		const Id taken = m_module.newId(), next = m_module.newId();
		m_module.selection(condition, taken, next, next);
		m_module.label(taken);
		m_module.opVoid(Op::ReturnValue, {value});
		m_module.label(next);
	}

	void fogFactorFunction()
	{
		m_module.beginFunction(m_fogFunction, m_float, m_module.typeFunction(m_float, {m_float, m_float}));
		const Id vertexFog = m_module.parameter(m_float);
		const Id depth = m_module.parameter(m_float);
		m_module.label();
		const Id zero = floatConstant(0.0f), one = floatConstant(1.0f);
		const auto clamped = [&](Id value) { return ext(Glsl450::FClamp, m_float, {value, zero, one}); };
		const Id fog = fixedRegister(2);
		const Id mode = m_module.op(Op::ConvertFToS, m_int, {component(fog, 0)});
		const auto modeIs = [&](int32_t value) { return m_module.op(Op::IEqual, m_bool, {mode, intConstant(value)}); };
		returnWhen(modeIs(1), clamped(vertexFog));
		{
			const Id taken = m_module.newId(), next = m_module.newId();
			m_module.selection(modeIs(2), taken, next, next);
			m_module.label(taken);
			const Id density = component(fixedRegister(2), 3);
			m_module.opVoid(Op::ReturnValue, {clamped(ext(Glsl450::Exp, m_float,
				{m_module.op(Op::FMul, m_float, {m_module.op(Op::FNegate, m_float, {depth}), density})}))});
			m_module.label(next);
		}
		{
			const Id taken = m_module.newId(), next = m_module.newId();
			m_module.selection(modeIs(3), taken, next, next);
			m_module.label(taken);
			const Id d = m_module.op(Op::FMul, m_float, {depth, component(fixedRegister(2), 3)});
			m_module.opVoid(Op::ReturnValue, {clamped(ext(Glsl450::Exp, m_float,
				{m_module.op(Op::FMul, m_float, {m_module.op(Op::FNegate, m_float, {d}), d})}))});
			m_module.label(next);
		}
		{
			const Id taken = m_module.newId(), next = m_module.newId();
			m_module.selection(modeIs(4), taken, next, next);
			m_module.label(taken);
			const Id end = component(fixedRegister(2), 2);
			const Id range = m_module.op(Op::FSub, m_float, {component(fixedRegister(2), 2), component(fixedRegister(2), 1)});
			const Id linear = m_module.op(Op::FDiv, m_float, {m_module.op(Op::FSub, m_float, {end, depth}),
				ext(Glsl450::FMax, m_float, {range, floatConstant(1.0e-6f)})});
			m_module.opVoid(Op::ReturnValue, {clamped(linear)});
			m_module.label(next);
		}
		m_module.opVoid(Op::ReturnValue, {one});
		m_module.endFunction();
	}

	void alphaPassFunction()
	{
		m_module.beginFunction(m_alphaFunction, m_bool, m_module.typeFunction(m_bool, {m_float}));
		const Id alpha = m_module.parameter(m_float);
		m_module.label();
		const Id yes = m_module.constantBool(true);
		const Id test = fixedRegister(0);
		returnWhen(m_module.op(Op::FOrdEqual, m_bool, {component(test, 0), floatConstant(0.0f)}), yes);
		const Id scaled = m_module.op(Op::FMul, m_float,
			{ext(Glsl450::FClamp, m_float, {alpha, floatConstant(0.0f), floatConstant(1.0f)}), floatConstant(255.0f)});
		const Id v = ext(Glsl450::Floor, m_float, {m_module.op(Op::FAdd, m_float, {scaled, floatConstant(0.5f)})});
		const Id r = component(fixedRegister(0), 1);
		const Id f = m_module.op(Op::ConvertFToS, m_int, {component(fixedRegister(0), 2)});
		const auto functionIs = [&](int32_t value) { return m_module.op(Op::IEqual, m_bool, {f, intConstant(value)}); };
		returnWhen(functionIs(1), m_module.constantBool(false));
		static const std::array<Op, 6> comparisons{Op::FOrdLessThan, Op::FOrdEqual, Op::FOrdLessThanEqual, Op::FOrdGreaterThan,
			Op::FUnordNotEqual, Op::FOrdGreaterThanEqual};
		for (int32_t i = 0; i < 6; ++i)
		{
			const Id taken = m_module.newId(), next = m_module.newId();
			m_module.selection(functionIs(i + 2), taken, next, next);
			m_module.label(taken);
			m_module.opVoid(Op::ReturnValue, {m_module.op(comparisons[i], m_bool, {v, r})});
			m_module.label(next);
		}
		m_module.opVoid(Op::ReturnValue, {yes});
		m_module.endFunction();
	}

	Id localVec4(Id initial)
	{
		const Id id = m_module.localVariable(m_functionVec4);
		store(id, initial);
		return id;
	}


	Id perVertexOutput(bool clip)
	{
		const Id clipArray = m_module.typeArray(m_float, clip ? clipPlaneSlots : 1);
		const Id cullArray = m_module.typeArray(m_float, 1);
		const Id perVertex = m_module.typeStruct({m_vec4, m_float, clipArray, cullArray});
		m_module.decorate(perVertex, Decoration::Block);
		m_module.memberDecorate(perVertex, 0, Decoration::BuiltIn, {static_cast<uint32_t>(BuiltIn::Position)});
		m_module.memberDecorate(perVertex, 0, Decoration::Invariant);
		m_module.memberDecorate(perVertex, 1, Decoration::BuiltIn, {static_cast<uint32_t>(BuiltIn::PointSize)});
		m_module.memberDecorate(perVertex, 2, Decoration::BuiltIn, {static_cast<uint32_t>(BuiltIn::ClipDistance)});
		m_module.memberDecorate(perVertex, 3, Decoration::BuiltIn, {static_cast<uint32_t>(BuiltIn::CullDistance)});
		return m_module.globalVariable(m_module.typePointer(StorageClass::Output, perVertex), StorageClass::Output);
	}

	void storePosition(Id perVertex, Id position, bool clip)
	{
		const Id outputVec4 = m_module.typePointer(StorageClass::Output, m_vec4);
		store(m_module.op(Op::AccessChain, outputVec4, {perVertex, intConstant(0)}), position);
		if (!clip)
			return;
		const Id outputFloat = m_module.typePointer(StorageClass::Output, m_float);
		for (uint32_t plane = 0; plane < clipPlaneSlots; ++plane)
		{
			const Id planeValue = uniformRegister(m_memberClip, intConstant(static_cast<int32_t>(plane)));
			const Id distance = m_module.op(Op::Dot, m_float, {planeValue, position});
			store(m_module.op(Op::AccessChain, outputFloat, {perVertex, intConstant(2), intConstant(static_cast<int32_t>(plane))}),
				distance);
		}
	}

	Module m_module;
	Id m_float = 0, m_int = 0, m_uint = 0, m_bool = 0, m_vec4 = 0, m_ivec4 = 0, m_bvec4 = 0;
	Id m_functionVec4 = 0, m_functionFloat = 0, m_functionIvec4 = 0, m_uniformVec4 = 0;
	Id m_uniform = 0;
	Id m_instance = 0;
	uint32_t m_memberC = 0, m_memberI = 0, m_memberB = 0, m_memberFixed = 0;
	uint32_t m_memberBumpMatrix = 0, m_memberBumpLuminance = 0, m_memberClip = 0;
	std::set<Id> m_strided;
	Id m_fogFunction = 0, m_alphaFunction = 0;
};

}
