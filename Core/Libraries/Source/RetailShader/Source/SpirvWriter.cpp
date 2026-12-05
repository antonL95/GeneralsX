#include "RetailShader/SpirvWriter.h"

#include "Analysis.h"
#include "RetailShader/SpirvBuilder.h"

#include <array>
#include <map>
#include <set>
#include <stdexcept>
#include <string>

namespace RetailShader
{

namespace
{

using namespace Spirv;

class Unsupported : public std::runtime_error
{
public:
	explicit Unsupported(const std::string &what) : std::runtime_error("own SPIR-V writer does not cover " + what) {}
};

class BytecodeWriter : private Analysis
{
public:
	BytecodeWriter(const Shader &shader, const Options &options) : Analysis(shader, options) {}

	std::vector<uint32_t> run()
	{
		if (m_shader.pixel || m_shader.major >= 3)
			throw Unsupported(std::string(m_shader.pixel ? "ps_" : "vs_") + std::to_string(m_shader.major) + "_" +
				std::to_string(m_shader.minor) + " yet");
		collect();
		types();
		m_module.capability(Capability::Shader);
		if (clipPlanes())
			m_module.capability(Capability::ClipDistance);
		uniformBlock();
		vertexInterface();
		const Id voidType = m_module.typeVoid();
		const Id main = m_module.beginFunction(voidType, m_module.typeFunction(voidType, {}));
		m_module.label();
		vertexLocals();
		for (const auto &instruction : m_shader.code)
		{
			if (instruction.coissue)
				throw Unsupported("co-issued instructions");
			statement(instruction);
		}
		if (!m_branches.empty() || !m_loops.empty())
			throw Unsupported("unbalanced flow control");
		vertexEpilogue();
		m_module.opVoid(Op::Return);
		m_module.endFunction();
		if (m_crel)
			relativeConstantFunction();
		m_module.entryPoint(ExecutionModel::Vertex, main, "main", m_interfaceIds);
		return m_module.words();
	}

private:
	bool clipPlanes() const { return !m_shader.pixel && m_options.clipPlanes; }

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

	void uniformBlock()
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
		if (m_interface.floatConstantsUsed)
		{
			m_memberC = static_cast<uint32_t>(members.size());
			addArray(m_vec4, m_interface.floatConstantsUsed);
		}
		if (m_interface.intConstantsUsed)
		{
			m_memberI = static_cast<uint32_t>(members.size());
			addArray(m_ivec4, m_interface.intConstantsUsed);
		}
		m_memberB = static_cast<uint32_t>(members.size());
		members.push_back(m_uint);
		offsets.push_back(offset);
		offset += uniformBoolBytes;
		for (unsigned i = 0; i < 3; ++i)
		{
			members.push_back(m_vec4);
			offsets.push_back(offset);
			offset += uniformRegisterBytes;
		}
		addArray(m_vec4, bumpStageCount);
		addArray(m_vec4, bumpStageCount);
		if (clipPlanes())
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
			{m_shader.pixel ? glslPixelConstantBinding : glslVertexConstantBinding});
		m_uniformVec4 = m_module.typePointer(StorageClass::Uniform, m_vec4);
	}

	Id uniformRegister(uint32_t member, Id index)
	{
		return load(m_module.op(Op::AccessChain, m_uniformVec4, {m_uniform, intConstant(static_cast<int32_t>(member)), index}),
			m_vec4);
	}

	void vertexInterface()
	{
		const Id inputPointer = m_module.typePointer(StorageClass::Input, m_vec4);
		for (const auto &[reg, slot] : m_inputs)
		{
			const Id id = m_module.globalVariable(inputPointer, StorageClass::Input);
			m_module.decorate(id, Decoration::Location, {reg});
			m_inputIds[reg] = id;
			m_interfaceIds.push_back(id);
		}
		const Id clipArray = m_module.typeArray(m_float, clipPlanes() ? clipPlaneSlots : 1);
		const Id cullArray = m_module.typeArray(m_float, 1);
		const Id perVertex = m_module.typeStruct({m_vec4, m_float, clipArray, cullArray});
		m_module.decorate(perVertex, Decoration::Block);
		m_module.memberDecorate(perVertex, 0, Decoration::BuiltIn, {static_cast<uint32_t>(BuiltIn::Position)});
		m_module.memberDecorate(perVertex, 0, Decoration::Invariant);
		m_module.memberDecorate(perVertex, 1, Decoration::BuiltIn, {static_cast<uint32_t>(BuiltIn::PointSize)});
		m_module.memberDecorate(perVertex, 2, Decoration::BuiltIn, {static_cast<uint32_t>(BuiltIn::ClipDistance)});
		m_module.memberDecorate(perVertex, 3, Decoration::BuiltIn, {static_cast<uint32_t>(BuiltIn::CullDistance)});
		m_perVertex = m_module.globalVariable(m_module.typePointer(StorageClass::Output, perVertex), StorageClass::Output);
		m_interfaceIds.push_back(m_perVertex);
		m_varyingSlots = m_varyings;
		for (uint32_t index = 0; index < 8; ++index)
			m_varyingSlots.emplace(varyingTexcoord + index, VaryingSlot{UsageTexcoord, index});
		for (uint32_t index = 0; index < 2; ++index)
			m_varyingSlots.emplace(varyingColor + index, VaryingSlot{UsageColor, index});
		m_varyingSlots.emplace(varyingFog, VaryingSlot{UsageFog, 0});
		const Id outputPointer = m_module.typePointer(StorageClass::Output, m_vec4);
		for (const auto &[location, slot] : m_varyingSlots)
		{
			const Id id = m_module.globalVariable(outputPointer, StorageClass::Output);
			m_module.decorate(id, Decoration::Location, {location});
			m_outputIds[location] = id;
			m_interfaceIds.push_back(id);
		}
	}

	Id localVec4(Id initial)
	{
		const Id id = m_module.localVariable(m_functionVec4);
		store(id, initial);
		return id;
	}

	void vertexLocals()
	{
		for (const auto &[reg, id] : m_inputIds)
			m_inputCopies[reg] = localVec4(load(id, m_vec4));
		const Id zero4 = splatConstant(0.0f);
		for (unsigned i = 0; i < m_temps; ++i)
			m_tempIds.push_back(localVec4(zero4));
		if (m_address)
		{
			m_addressId = m_module.localVariable(m_functionIvec4);
			const Id zero = intConstant(0);
			store(m_addressId, m_module.constantComposite(m_ivec4, {zero, zero, zero, zero}));
		}
		m_oPos = localVec4(m_module.constantComposite(m_vec4,
			{floatConstant(0.0f), floatConstant(0.0f), floatConstant(0.0f), floatConstant(1.0f)}));
		m_oFog = m_module.localVariable(m_functionFloat);
		store(m_oFog, floatConstant(0.0f));
		m_oPts = m_module.localVariable(m_functionFloat);
		store(m_oPts, floatConstant(0.0f));
		for (unsigned i = 0; i < 2; ++i)
			m_oD[i] = localVec4(zero4);
		for (unsigned i = 0; i < 8; ++i)
			m_oT[i] = localVec4(zero4);
	}

	void vertexEpilogue()
	{
		const Id p = load(m_oPos, m_vec4);
		const Id outputVec4 = m_module.typePointer(StorageClass::Output, m_vec4);
		store(m_module.op(Op::AccessChain, outputVec4, {m_perVertex, intConstant(0)}), p);
		if (clipPlanes())
		{
			const Id outputFloat = m_module.typePointer(StorageClass::Output, m_float);
			for (uint32_t plane = 0; plane < clipPlaneSlots; ++plane)
			{
				const Id planeValue = uniformRegister(m_memberClip, intConstant(static_cast<int32_t>(plane)));
				const Id distance = m_module.op(Op::Dot, m_float, {planeValue, p});
				store(m_module.op(Op::AccessChain, outputFloat, {m_perVertex, intConstant(2), intConstant(static_cast<int32_t>(plane))}),
					distance);
			}
		}
		const Id zero = floatConstant(0.0f), one = floatConstant(1.0f);
		for (const auto &[location, slot] : m_varyingSlots)
		{
			Id value;
			if (!m_varyings.count(location))
				value = splatConstant(0.0f);
			else if (slot.usage == UsageTexcoord)
				value = load(m_oT.at(slot.index), m_vec4);
			else if (slot.usage == UsageColor)
				value = ext(Glsl450::FClamp, m_vec4, {load(m_oD.at(slot.index), m_vec4), splatConstant(0.0f), splatConstant(1.0f)});
			else
				value = vec4(ext(Glsl450::FClamp, m_float, {load(m_oFog, m_float), zero, one}), zero, zero, zero);
			store(m_outputIds.at(location), value);
		}
	}

	Id relativeIndex(const Source &operand)
	{
		if (operand.relativeType != RegAddress || !m_addressId)
			throw Unsupported("relative addressing through register type " + std::to_string(operand.relativeType));
		const Id address = load(m_addressId, m_ivec4);
		return m_module.op(Op::IAdd, m_int,
			{component(address, operand.relativeComponent, m_int), intConstant(static_cast<int32_t>(operand.index))});
	}

	Id relativeConstant(Id index)
	{
		if (!m_crel)
		{
			m_crel = m_module.newId();
			m_crelType = m_module.typeFunction(m_vec4, {m_int});
		}
		return m_module.op(Op::FunctionCall, m_vec4, {m_crel, index});
	}

	void relativeConstantFunction()
	{
		m_module.beginFunction(m_crel, m_vec4, m_crelType);
		const Id index = m_module.parameter(m_int);
		m_module.label();
		const auto returnWhen = [&](Id condition, Id value) {
			const Id taken = m_module.newId(), next = m_module.newId();
			m_module.selection(condition, taken, next, next);
			m_module.label(taken);
			m_module.opVoid(Op::ReturnValue, {value});
			m_module.label(next);
		};
		const Id below = m_module.op(Op::SLessThan, m_bool, {index, intConstant(0)});
		const Id above = m_module.op(Op::SGreaterThan, m_bool,
			{index, intConstant(static_cast<int32_t>(m_interface.floatConstantsUsed - 1))});
		returnWhen(m_module.op(Op::LogicalOr, m_bool, {below, above}), splatConstant(0.0f));
		for (const auto &[reg, values] : m_floatDefs)
			returnWhen(m_module.op(Op::IEqual, m_bool, {index, intConstant(static_cast<int32_t>(reg))}), literal(values));
		m_module.opVoid(Op::ReturnValue, {uniformRegister(m_memberC, index)});
		m_module.endFunction();
	}

	Id literal(const std::array<uint32_t, 4> &values)
	{
		return m_module.constantComposite(m_vec4, {m_module.constantFloatBits(values[0]), m_module.constantFloatBits(values[1]),
			m_module.constantFloatBits(values[2]), m_module.constantFloatBits(values[3])});
	}

	Id registerValue(uint32_t type, uint32_t index)
	{
		switch (type)
		{
			case RegTemp: return load(m_tempIds.at(index), m_vec4);
			case RegInput: return load(m_inputCopies.at(index), m_vec4);
			case RegConst:
			{
				const auto def = m_floatDefs.find(index);
				if (def != m_floatDefs.end())
					return literal(def->second);
				return uniformRegister(m_memberC, intConstant(static_cast<int32_t>(index)));
			}
			case RegAddress:
				if (!m_addressId)
					throw Unsupported("address register read before a write");
				return m_module.op(Op::ConvertSToF, m_vec4, {load(m_addressId, m_ivec4)});
			case RegRasterOut:
				if (index == 0)
					return load(m_oPos, m_vec4);
				return splat(load(index == 1 ? m_oFog : m_oPts, m_float));
			case RegAttrOut: return load(m_oD.at(index), m_vec4);
			case RegTexcoordOut: return load(m_oT.at(index), m_vec4);
		}
		throw Unsupported("register type " + std::to_string(type) + " as a source");
	}

	Id swizzle(Id value, const std::array<uint8_t, 4> &order)
	{
		if (order == std::array<uint8_t, 4>{0, 1, 2, 3})
			return value;
		return m_module.op(Op::VectorShuffle, m_vec4, {value, value, order[0], order[1], order[2], order[3]});
	}

	Id source(const Source &operand)
	{
		Id base;
		if (operand.relative)
		{
			if (operand.type != RegConst)
				throw Unsupported("relative addressing of a non constant register");
			base = relativeConstant(relativeIndex(operand));
		}
		else
			base = registerValue(operand.type, operand.index);
		if (operand.modifier == ModDz || operand.modifier == ModDw)
			throw Unsupported("projective source modifiers");
		base = swizzle(base, operand.swizzle);
		switch (operand.modifier)
		{
			case ModNone: return base;
			case ModNeg: return m_module.op(Op::FNegate, m_vec4, {base});
			case ModBias: return m_module.op(Op::FSub, m_vec4, {base, splatConstant(0.5f)});
			case ModBiasNeg:
				return m_module.op(Op::FNegate, m_vec4, {m_module.op(Op::FSub, m_vec4, {base, splatConstant(0.5f)})});
			case ModSign: return signed2(base);
			case ModSignNeg: return m_module.op(Op::FNegate, m_vec4, {signed2(base)});
			case ModComp: return m_module.op(Op::FSub, m_vec4, {splatConstant(1.0f), base});
			case ModX2: return m_module.op(Op::VectorTimesScalar, m_vec4, {base, floatConstant(2.0f)});
			case ModX2Neg:
				return m_module.op(Op::FNegate, m_vec4, {m_module.op(Op::VectorTimesScalar, m_vec4, {base, floatConstant(2.0f)})});
			case ModAbs: return ext(Glsl450::FAbs, m_vec4, {base});
			case ModAbsNeg: return m_module.op(Op::FNegate, m_vec4, {ext(Glsl450::FAbs, m_vec4, {base})});
		}
		throw Unsupported("source modifier " + std::to_string(operand.modifier));
	}

	Id signed2(Id base)
	{
		return m_module.op(Op::FSub, m_vec4, {m_module.op(Op::VectorTimesScalar, m_vec4, {base, floatConstant(2.0f)}),
			splatConstant(1.0f)});
	}

	Id scalarSource(const Instruction &instruction, size_t index)
	{
		Source copy = instruction.sources.at(index);
		const uint8_t first = copy.swizzle[0];
		copy.swizzle = {first, first, first, first};
		return component(source(copy), 0);
	}

	Id mul1(Id a, Id b)
	{
		const Id zero = floatConstant(0.0f);
		const Id either = m_module.op(Op::LogicalOr, m_bool,
			{m_module.op(Op::FOrdEqual, m_bool, {a, zero}), m_module.op(Op::FOrdEqual, m_bool, {b, zero})});
		return m_module.op(Op::Select, m_float, {either, zero, m_module.op(Op::FMul, m_float, {a, b})});
	}

	Id mulVector(Id a, Id b)
	{
		std::array<Id, 4> parts{};
		for (uint32_t i = 0; i < 4; ++i)
			parts[i] = mul1(component(a, i), component(b, i));
		return vec4(parts[0], parts[1], parts[2], parts[3]);
	}

	Id dp3(Id a, Id b)
	{
		const Id xy = m_module.op(Op::FAdd, m_float, {mul1(component(a, 0), component(b, 0)), mul1(component(a, 1), component(b, 1))});
		return m_module.op(Op::FAdd, m_float, {xy, mul1(component(a, 2), component(b, 2))});
	}

	Id dp4(Id a, Id b)
	{
		return m_module.op(Op::FAdd, m_float, {dp3(a, b), mul1(component(a, 3), component(b, 3))});
	}

	Id rcp(Id x)
	{
		const Id one = floatConstant(1.0f);
		return m_module.op(Op::Select, m_float, {m_module.op(Op::FOrdEqual, m_bool, {x, one}), one,
			m_module.op(Op::FDiv, m_float, {one, x})});
	}

	Id rsq(Id x)
	{
		const Id one = floatConstant(1.0f);
		const Id a = ext(Glsl450::FAbs, m_float, {x});
		return m_module.op(Op::Select, m_float, {m_module.op(Op::FOrdEqual, m_bool, {a, one}), one,
			ext(Glsl450::InverseSqrt, m_float, {a})});
	}

	Id log(Id x) { return ext(Glsl450::Log2, m_float, {ext(Glsl450::FAbs, m_float, {x})}); }

	Id compareSelect(Op compare, Id a, Id b, Id whenTrue, Id whenFalse)
	{
		return m_module.op(Op::Select, m_vec4, {m_module.op(compare, m_bvec4, {a, b}), whenTrue, whenFalse});
	}

	Id lit(Id s)
	{
		const Id zero = floatConstant(0.0f), one = floatConstant(1.0f);
		const Id x = component(s, 0), y = component(s, 1);
		const Id p = ext(Glsl450::FClamp, m_float, {component(s, 3), floatConstant(-127.9961f), floatConstant(127.9961f)});
		const Id xPositive = m_module.op(Op::FOrdGreaterThan, m_bool, {x, zero});
		const Id yPositive = m_module.op(Op::FOrdGreaterThan, m_bool, {y, zero});
		const Id power = ext(Glsl450::Exp2, m_float, {m_module.op(Op::FMul, m_float, {p, ext(Glsl450::Log2, m_float, {y})})});
		const Id ry = m_module.op(Op::Select, m_float, {xPositive, x, zero});
		const Id rz = m_module.op(Op::Select, m_float,
			{m_module.op(Op::LogicalAnd, m_bool, {xPositive, yPositive}), power, zero});
		return vec4(one, ry, rz, one);
	}

	Id normalize(Id v)
	{
		const Id d = dp3(v, v);
		const Id isZero = m_module.op(Op::FOrdEqual, m_bool, {d, floatConstant(0.0f)});
		const Id scaled = m_module.op(Op::VectorTimesScalar, m_vec4, {v, ext(Glsl450::InverseSqrt, m_float, {d})});
		const Id condition = m_module.op(Op::CompositeConstruct, m_bvec4, {isZero, isZero, isZero, isZero});
		return m_module.op(Op::Select, m_vec4, {condition, splatConstant(0.0f), scaled});
	}

	Id boolSource(const Source &operand)
	{
		if (operand.type != RegConstBool)
			throw Unsupported("condition register type " + std::to_string(operand.type));
		Id value;
		const auto def = m_boolDefs.find(operand.index);
		if (def != m_boolDefs.end())
			value = m_module.constantBool(def->second);
		else
		{
			const Id pointer = m_module.op(Op::AccessChain, m_module.typePointer(StorageClass::Uniform, m_uint),
				{m_uniform, intConstant(static_cast<int32_t>(m_memberB))});
			const Id bits = m_module.op(Op::BitwiseAnd, m_uint, {load(pointer, m_uint), m_module.constantUint(1u << operand.index)});
			value = m_module.op(Op::INotEqual, m_bool, {bits, m_module.constantUint(0)});
		}
		return operand.modifier == ModNot ? m_module.op(Op::LogicalNot, m_bool, {value}) : value;
	}

	Id intRegisterComponent(uint32_t index, uint32_t component)
	{
		const auto def = m_intDefs.find(index);
		if (def != m_intDefs.end())
			return intConstant(static_cast<int32_t>(def->second[component]));
		const Id pointer = m_module.op(Op::AccessChain, m_module.typePointer(StorageClass::Uniform, m_ivec4),
			{m_uniform, intConstant(static_cast<int32_t>(m_memberI)), intConstant(static_cast<int32_t>(index))});
		return this->component(load(pointer, m_ivec4), component, m_int);
	}

	Id intVariable(Id initial)
	{
		const Id id = m_module.localVariable(m_module.typePointer(StorageClass::Function, m_int));
		store(id, initial);
		return id;
	}

	void beginLoop(const Instruction &instruction)
	{
		const Source &constant = instruction.sources.at(0);
		Loop loop{};
		loop.counter = intVariable(intConstant(0));
		loop.header = m_module.newId();
		loop.check = m_module.newId();
		loop.body = m_module.newId();
		loop.continueTarget = m_module.newId();
		loop.merge = m_module.newId();
		m_module.opVoid(Op::Branch, {loop.header});
		m_module.label(loop.header);
		m_module.loopHeader(loop.merge, loop.continueTarget, loop.check);
		m_module.label(loop.check);
		const Id limit = ext(Glsl450::SMin, m_int, {intRegisterComponent(constant.index, 0), intConstant(255)});
		const Id running = m_module.op(Op::SLessThan, m_bool, {load(loop.counter, m_int), limit});
		m_module.opVoid(Op::BranchConditional, {running, loop.body, loop.merge});
		m_module.label(loop.body);
		m_loops.push_back(loop);
	}

	void endLoop()
	{
		if (m_loops.empty())
			throw Unsupported("loop end without a loop");
		const Loop loop = m_loops.back();
		m_loops.pop_back();
		m_module.opVoid(Op::Branch, {loop.continueTarget});
		m_module.label(loop.continueTarget);
		store(loop.counter, m_module.op(Op::IAdd, m_int, {load(loop.counter, m_int), intConstant(1)}));
		m_module.opVoid(Op::Branch, {loop.header});
		m_module.label(loop.merge);
	}

	Id matrix(const Instruction &instruction)
	{
		unsigned rows = 4, columns = 4;
		switch (instruction.opcode)
		{
			case OpM4x3: rows = 3; break;
			case OpM3x4: columns = 3; break;
			case OpM3x3: rows = 3; columns = 3; break;
			case OpM3x2: rows = 2; columns = 3; break;
		}
		std::array<Id, 4> parts{};
		for (unsigned row = 0; row < 4; ++row)
		{
			if (row >= rows)
			{
				parts[row] = floatConstant(0.0f);
				continue;
			}
			Source matrixRow = instruction.sources.at(1);
			matrixRow.index += row;
			const Id vector = source(instruction.sources.at(0));
			const Id rowValue = source(matrixRow);
			parts[row] = columns == 4 ? dp4(vector, rowValue) : dp3(vector, rowValue);
		}
		return vec4(parts[0], parts[1], parts[2], parts[3]);
	}

	Id value(const Instruction &instruction)
	{
		const auto src = [&](size_t i) { return source(instruction.sources.at(i)); };
		const auto x = [&](size_t i) { return scalarSource(instruction, i); };
		const Id zero4 = splatConstant(0.0f), one4 = splatConstant(1.0f);
		switch (instruction.opcode)
		{
			case OpMov: case OpMova: return src(0);
			case OpAdd: return m_module.op(Op::FAdd, m_vec4, {src(0), src(1)});
			case OpSub: return m_module.op(Op::FSub, m_vec4, {src(0), src(1)});
			case OpMul: return mulVector(src(0), src(1));
			case OpMad:
			{
				const Id product = mulVector(src(0), src(1));
				return m_module.op(Op::FAdd, m_vec4, {product, src(2)});
			}
			case OpRcp: return splat(rcp(x(0)));
			case OpRsq: return splat(rsq(x(0)));
			case OpExp: return splat(ext(Glsl450::Exp2, m_float, {x(0)}));
			case OpExpp:
			{
				const Id value = x(0);
				const Id f = ext(Glsl450::Floor, m_float, {value});
				return vec4(ext(Glsl450::Exp2, m_float, {f}), m_module.op(Op::FSub, m_float, {value, f}),
					ext(Glsl450::Exp2, m_float, {value}), floatConstant(1.0f));
			}
			case OpLog: case OpLogp: return splat(log(x(0)));
			case OpDp3: return splat(dp3(src(0), src(1)));
			case OpDp4: return splat(dp4(src(0), src(1)));
			case OpMin: return ext(Glsl450::FMin, m_vec4, {src(0), src(1)});
			case OpMax: return ext(Glsl450::FMax, m_vec4, {src(0), src(1)});
			case OpSlt: return compareSelect(Op::FOrdLessThan, src(0), src(1), one4, zero4);
			case OpSge: return compareSelect(Op::FOrdGreaterThanEqual, src(0), src(1), one4, zero4);
			case OpLit: return lit(src(0));
			case OpNrm: return normalize(src(0));
			case OpSinCos:
			{
				const Id angle = x(0);
				return vec4(ext(Glsl450::Cos, m_float, {angle}), ext(Glsl450::Sin, m_float, {angle}), floatConstant(0.0f),
					floatConstant(0.0f));
			}
			case OpLrp:
			{
				const Id c = src(2);
				const Id product = mulVector(src(0), m_module.op(Op::FSub, m_vec4, {src(1), src(2)}));
				return m_module.op(Op::FAdd, m_vec4, {c, product});
			}
			case OpFrc:
			{
				const Id value = src(0);
				return m_module.op(Op::FSub, m_vec4, {value, ext(Glsl450::Floor, m_vec4, {value})});
			}
			case OpM4x4: case OpM4x3: case OpM3x4: case OpM3x3: case OpM3x2: return matrix(instruction);
		}
		throw Unsupported(std::string("opcode ") + opcodeName(instruction.opcode));
	}

	Id targetPointer(const Destination &destination)
	{
		switch (destination.type)
		{
			case RegTemp: return m_tempIds.at(destination.index);
			case RegRasterOut:
				if (destination.index == 0)
					return m_oPos;
				return destination.index == 1 ? m_oFog : m_oPts;
			case RegAttrOut: return m_oD.at(destination.index);
			case RegTexcoordOut: return m_oT.at(destination.index);
		}
		throw Unsupported("register type " + std::to_string(destination.type) + " as a destination");
	}

	Id merge(Id old, Id fresh, uint32_t mask, Id type)
	{
		std::vector<uint32_t> operands{old, fresh};
		for (uint32_t i = 0; i < 4; ++i)
			operands.push_back(mask & (1u << i) ? 4 + i : i);
		return m_module.op(Op::VectorShuffle, type, operands);
	}

	void storeResult(const Instruction &instruction, Id result)
	{
		const auto &destination = instruction.destination;
		if (instruction.predicated)
			throw Unsupported("predicated writes");
		const uint32_t mask = destination.mask ? destination.mask : 0xfu;
		if (destination.shift > 0)
			result = m_module.op(Op::VectorTimesScalar, m_vec4, {result, floatConstant(static_cast<float>(1u << destination.shift))});
		else if (destination.shift < 0)
			result = m_module.op(Op::FDiv, m_vec4, {result, splatConstant(static_cast<float>(1u << -destination.shift))});
		if (destination.saturate)
			result = ext(Glsl450::FClamp, m_vec4, {result, splatConstant(0.0f), splatConstant(1.0f)});
		if (destination.type == RegAddress)
		{
			if (!m_addressId)
				throw Unsupported("address register write without a declaration");
			const Id rounding = m_shader.major < 2 ? result : m_module.op(Op::FAdd, m_vec4, {result, splatConstant(0.5f)});
			const Id rounded = m_module.op(Op::ConvertFToS, m_ivec4, {ext(Glsl450::Floor, m_vec4, {rounding})});
			store(m_addressId, merge(load(m_addressId, m_ivec4), rounded, mask, m_ivec4));
			return;
		}
		const Id target = targetPointer(destination);
		if (destination.type == RegRasterOut && destination.index != 0)
		{
			store(target, component(result, 0));
			return;
		}
		if (mask == 0xfu)
			store(target, result);
		else
			store(target, merge(load(target, m_vec4), result, mask, m_vec4));
	}

	void statement(const Instruction &instruction)
	{
		switch (instruction.opcode)
		{
			case OpDcl: case OpDef: case OpDefi: case OpDefb: case OpNop:
				return;
			case OpRep: beginLoop(instruction); return;
			case OpEndRep: endLoop(); return;
			case OpIf:
			{
				const Branch branch{m_module.newId(), m_module.newId(), m_module.newId(), false};
				m_module.selection(boolSource(instruction.sources.at(0)), branch.then, branch.otherwise, branch.merge);
				m_module.label(branch.then);
				m_branches.push_back(branch);
				return;
			}
			case OpElse:
			{
				if (m_branches.empty() || m_branches.back().elseSeen)
					throw Unsupported("else without an if");
				auto &branch = m_branches.back();
				m_module.opVoid(Op::Branch, {branch.merge});
				m_module.label(branch.otherwise);
				branch.elseSeen = true;
				return;
			}
			case OpEndIf:
			{
				if (m_branches.empty())
					throw Unsupported("endif without an if");
				const Branch branch = m_branches.back();
				m_branches.pop_back();
				m_module.opVoid(Op::Branch, {branch.merge});
				if (!branch.elseSeen)
				{
					m_module.label(branch.otherwise);
					m_module.opVoid(Op::Branch, {branch.merge});
				}
				m_module.label(branch.merge);
				return;
			}
		}
		storeResult(instruction, value(instruction));
	}

	struct Branch
	{
		Id then;
		Id otherwise;
		Id merge;
		bool elseSeen;
	};

	struct Loop
	{
		Id counter;
		Id header;
		Id check;
		Id body;
		Id continueTarget;
		Id merge;
	};

	Module m_module;
	std::vector<Loop> m_loops;
	std::vector<Branch> m_branches;
	Id m_float = 0, m_int = 0, m_uint = 0, m_bool = 0, m_vec4 = 0, m_ivec4 = 0, m_bvec4 = 0;
	Id m_functionVec4 = 0, m_functionFloat = 0, m_functionIvec4 = 0, m_uniformVec4 = 0;
	Id m_uniform = 0, m_perVertex = 0;
	uint32_t m_memberC = 0, m_memberI = 0, m_memberB = 0, m_memberClip = 0;
	std::set<Id> m_strided;
	std::map<uint32_t, Id> m_inputIds, m_inputCopies, m_outputIds;
	std::map<uint32_t, VaryingSlot> m_varyingSlots;
	std::vector<Id> m_interfaceIds, m_tempIds;
	Id m_addressId = 0, m_oPos = 0, m_oFog = 0, m_oPts = 0;
	std::array<Id, 2> m_oD{};
	std::array<Id, 8> m_oT{};
	Id m_crel = 0, m_crelType = 0;
};

}

std::optional<std::vector<uint32_t>> writeSpirv(const Shader &shader, const Options &options, std::string &error)
{
	try
	{
		return BytecodeWriter(shader, options).run();
	}
	catch (const std::exception &failure)
	{
		error = failure.what();
		if (error.rfind("own SPIR-V writer", 0) != 0)
			error = "own SPIR-V writer: " + error;
		return std::nullopt;
	}
}

}
