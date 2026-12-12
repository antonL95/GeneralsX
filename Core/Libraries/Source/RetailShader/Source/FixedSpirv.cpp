#include "RetailShader/SpirvWriter.h"

#include "SpirvWriterBase.h"

#include <functional>
#include <map>
#include <set>

namespace RetailShader
{

namespace
{

using namespace SpirvWriting;

constexpr uint32_t fixedVaryingCount = varyingFog + 1;

class FixedPixelWriter : private WriterBase
{
public:
	explicit FixedPixelWriter(const FixedPixelKey &key) : m_key(key) {}

	std::vector<uint32_t> run()
	{
		if (m_key.pointSprite)
			throw Unsupported("fixed function point sprites");
		uint32_t stageCount = 0;
		while (stageCount < fixedStageCount && m_key.stages[stageCount].colorOperation != StageOperation::Disable)
			++stageCount;
		for (uint32_t stage = 0; stage < stageCount; ++stage)
			check(stage);
		types();
		m_vec3 = m_module.typeVector(m_float, 3);
		m_module.capability(Capability::Shader);
		uniformBlock(true, FixedRegister::pixelCount, 0, false);
		interface(stageCount);
		const Id voidType = m_module.typeVoid();
		const Id main = m_module.beginFunction(voidType, m_module.typeFunction(voidType, {}));
		m_module.label();
		m_fogFunction = m_module.newId();
		m_alphaFunction = m_module.newId();
		m_diffuse = input(varyingColor);
		m_specular = input(varyingColor + 1);
		m_current = m_diffuse;
		const Id zero = floatConstant(0.0f);
		m_bumpOffset = m_module.constantComposite(m_vec3, {zero, zero, zero});
		for (uint32_t stage = 0; stage < stageCount; ++stage)
			stageCode(stage);
		if (m_key.specularAdd)
			m_current = withRgb(m_current, clamp3(m_module.op(Op::FAdd, m_vec3, {rgb(m_current), rgb(m_specular)})));
		const Id depth = m_module.op(Op::FDiv, m_float, {floatConstant(1.0f), component(load(m_fragCoord, m_vec4), 3)});
		const Id factor = m_module.op(Op::FunctionCall, m_float, {m_fogFunction, component(input(varyingFog), 0), depth});
		const Id fogColour = fixedRegister(1);
		const Id mixed = ext(Glsl450::FMix, m_vec3, {rgb(fogColour), rgb(m_current),
			m_module.op(Op::CompositeConstruct, m_vec3, {factor, factor, factor})});
		m_current = withRgb(m_current, mixed);
		const Id passes = m_module.op(Op::FunctionCall, m_bool, {m_alphaFunction, component(m_current, 3)});
		discardWhen(m_module.op(Op::LogicalNot, m_bool, {passes}));
		store(m_colourOutput, m_current);
		m_module.opVoid(Op::Return);
		m_module.endFunction();
		fogFactorFunction();
		alphaPassFunction();
		m_module.entryPoint(ExecutionModel::Fragment, main, "main", m_interfaceIds);
		m_module.executionMode(main, ExecutionMode::OriginUpperLeft);
		return m_module.words();
	}

private:
	static bool usesTexture(StageOperation operation, const std::array<uint8_t, 3> &arguments)
	{
		if (operation == StageOperation::Disable)
			return false;
		if (operation == StageOperation::BlendTextureAlpha || operation == StageOperation::BlendTextureAlphaPremultiplied ||
			operation == StageOperation::BumpEnvMap || operation == StageOperation::BumpEnvMapLuminance)
			return true;
		for (const uint8_t argument : arguments)
			if ((argument & StageArgument::SelectMask) == StageArgument::Texture)
				return true;
		return false;
	}

	static bool bump(StageOperation operation)
	{
		return operation == StageOperation::BumpEnvMap || operation == StageOperation::BumpEnvMapLuminance;
	}

	static bool covered(StageOperation operation, bool alpha)
	{
		switch (operation)
		{
			case StageOperation::SelectArg1:
			case StageOperation::SelectArg2:
			case StageOperation::Modulate:
			case StageOperation::Add:
				return true;
			case StageOperation::Modulate2x:
			case StageOperation::ModulateAlphaAddColor:
			case StageOperation::BlendCurrentAlpha:
			case StageOperation::BumpEnvMap:
			case StageOperation::BumpEnvMapLuminance:
				return !alpha;
			default:
				return false;
		}
	}

	static void checkArguments(const std::array<uint8_t, 3> &arguments)
	{
		for (const uint8_t argument : arguments)
		{
			const uint8_t select = argument & StageArgument::SelectMask;
			if (select != StageArgument::Diffuse && select != StageArgument::Current && select != StageArgument::Texture &&
				select != StageArgument::Factor)
				throw Unsupported("fixed function stage argument " + std::to_string(argument));
			if (argument & StageArgument::Complement)
				throw Unsupported("fixed function complemented stage arguments");
		}
	}

	void check(uint32_t stage) const
	{
		const FixedPixelStage &key = m_key.stages[stage];
		if (!covered(key.colorOperation, false))
			throw Unsupported("fixed function colour operation " + std::to_string(static_cast<uint32_t>(key.colorOperation)));
		if (bump(key.colorOperation))
		{
			if (stage + 1 >= fixedStageCount || m_key.stages[stage + 1].colorOperation == StageOperation::Disable)
				throw Unsupported("bump stage without a following stage");
		}
		else
		{
			if (key.alphaOperation != StageOperation::Disable && !covered(key.alphaOperation, true))
				throw Unsupported("fixed function alpha operation " + std::to_string(static_cast<uint32_t>(key.alphaOperation)));
			checkArguments(key.colorArguments);
			if (key.alphaOperation != StageOperation::Disable)
				checkArguments(key.alphaArguments);
		}
		if (key.resultTemp)
			throw Unsupported("fixed function results in the temporary register");
		if (key.projected)
			throw Unsupported("fixed function projected textures");
		if (key.texture != TextureKind::Texture2D)
			throw Unsupported("fixed function cube or volume textures");
	}

	bool sampled(uint32_t stage) const
	{
		const FixedPixelStage &key = m_key.stages[stage];
		return key.textureBound && (usesTexture(key.colorOperation, key.colorArguments) ||
			(key.alphaOperation != StageOperation::Disable && usesTexture(key.alphaOperation, key.alphaArguments)));
	}

	void interface(uint32_t stageCount)
	{
		std::set<uint32_t> locations{varyingColor, varyingColor + 1, varyingFog};
		for (uint32_t stage = 0; stage < stageCount; ++stage)
			if (sampled(stage))
				locations.insert(varyingTexcoord + stage);
		const Id inputPointer = m_module.typePointer(StorageClass::Input, m_vec4);
		for (const uint32_t location : locations)
		{
			const Id id = m_module.globalVariable(inputPointer, StorageClass::Input);
			m_module.decorate(id, Decoration::Location, {location});
			m_inputs[location] = id;
			m_interfaceIds.push_back(id);
		}
		m_fragCoord = m_module.globalVariable(inputPointer, StorageClass::Input);
		m_module.decorate(m_fragCoord, Decoration::BuiltIn, {static_cast<uint32_t>(BuiltIn::FragCoord)});
		m_interfaceIds.push_back(m_fragCoord);
		const Id samplerType = m_module.typeSampledImage(Dim::Dim2D);
		const Id samplerPointer = m_module.typePointer(StorageClass::UniformConstant, samplerType);
		for (uint32_t stage = 0; stage < stageCount; ++stage)
		{
			if (!sampled(stage))
				continue;
			const Id id = m_module.globalVariable(samplerPointer, StorageClass::UniformConstant);
			m_module.decorate(id, Decoration::DescriptorSet, {0});
			m_module.decorate(id, Decoration::Binding, {glslPixelTextureBinding + stage});
			m_samplers[stage] = id;
		}
		m_samplerType = samplerType;
		m_colourOutput = m_module.globalVariable(m_module.typePointer(StorageClass::Output, m_vec4), StorageClass::Output);
		m_module.decorate(m_colourOutput, Decoration::Location, {0});
		m_interfaceIds.push_back(m_colourOutput);
	}

	Id input(uint32_t location) { return load(m_inputs.at(location), m_vec4); }
	Id rgb(Id value) { return m_module.op(Op::VectorShuffle, m_vec3, {value, value, 0, 1, 2}); }
	Id withRgb(Id value, Id colour) { return m_module.op(Op::VectorShuffle, m_vec4, {value, colour, 4, 5, 6, 3}); }
	Id clamp3(Id value)
	{
		const Id zero = floatConstant(0.0f), one = floatConstant(1.0f);
		return ext(Glsl450::FClamp, m_vec3, {value, m_module.constantComposite(m_vec3, {zero, zero, zero}),
			m_module.constantComposite(m_vec3, {one, one, one})});
	}

	Id argument(uint8_t value, bool alpha, Id texture)
	{
		Id base = 0;
		switch (value & StageArgument::SelectMask)
		{
			case StageArgument::Diffuse: base = m_diffuse; break;
			case StageArgument::Current: base = m_current; break;
			case StageArgument::Texture: base = texture; break;
			default: base = uniformRegister(m_memberC, intConstant(static_cast<int32_t>(FixedRegister::textureFactor))); break;
		}
		if (value & StageArgument::AlphaReplicate || alpha)
			base = splat(component(base, 3));
		return base;
	}

	Id colourOperation(StageOperation op, Id x1, Id x2, Id a1)
	{
		switch (op)
		{
			case StageOperation::SelectArg1: return x1;
			case StageOperation::SelectArg2: return x2;
			case StageOperation::Modulate: return m_module.op(Op::FMul, m_vec3, {x1, x2});
			case StageOperation::Add: return m_module.op(Op::FAdd, m_vec3, {x1, x2});
			case StageOperation::Modulate2x:
				return m_module.op(Op::FMul, m_vec3, {m_module.op(Op::VectorTimesScalar, m_vec3, {x1, floatConstant(2.0f)}), x2});
			case StageOperation::ModulateAlphaAddColor:
				return m_module.op(Op::FAdd, m_vec3, {x1, m_module.op(Op::VectorTimesScalar, m_vec3, {x2, component(a1, 3)})});
			default:
			{
				const Id weight = component(m_current, 3);
				return ext(Glsl450::FMix, m_vec3, {x2, x1, m_module.op(Op::CompositeConstruct, m_vec3, {weight, weight, weight})});
			}
		}
	}

	Id alphaOperation(StageOperation op, Id x1, Id x2)
	{
		switch (op)
		{
			case StageOperation::SelectArg1: return x1;
			case StageOperation::SelectArg2: return x2;
			case StageOperation::Add: return m_module.op(Op::FAdd, m_float, {x1, x2});
			default: return m_module.op(Op::FMul, m_float, {x1, x2});
		}
	}

	void stageCode(uint32_t stage)
	{
		const FixedPixelStage &key = m_key.stages[stage];
		const bool bumped = stage > 0 && bump(m_key.stages[stage - 1].colorOperation);
		const Id zero = floatConstant(0.0f);
		Id texture = key.textureBound ? splatConstant(1.0f) : vec4(zero, zero, zero, floatConstant(1.0f));
		if (sampled(stage))
		{
			const Id coordinate = input(varyingTexcoord + stage);
			const Id vec2 = m_module.typeVector(m_float, 2);
			Id coordinates = m_module.op(Op::VectorShuffle, vec2, {coordinate, coordinate, 0, 1});
			if (bumped)
			{
				const Id matrix = uniformRegister(m_memberBumpMatrix, intConstant(static_cast<int32_t>(stage - 1)));
				const Id bx = component(m_bumpOffset, 0);
				const Id by = component(m_bumpOffset, 1);
				const Id du = m_module.op(Op::FAdd, m_float, {
					m_module.op(Op::FMul, m_float, {component(matrix, 0), bx}),
					m_module.op(Op::FMul, m_float, {component(matrix, 2), by})
				});
				const Id dv = m_module.op(Op::FAdd, m_float, {
					m_module.op(Op::FMul, m_float, {component(matrix, 1), bx}),
					m_module.op(Op::FMul, m_float, {component(matrix, 3), by})
				});
				coordinates = m_module.op(Op::FAdd, vec2, {coordinates, m_module.op(Op::CompositeConstruct, vec2, {du, dv})});
			}
			texture = m_module.op(Op::ImageSampleImplicitLod, m_vec4, {load(m_samplers.at(stage), m_samplerType), coordinates});
			if (bumped && m_key.stages[stage - 1].colorOperation == StageOperation::BumpEnvMapLuminance)
			{
				const Id luminance = uniformRegister(m_memberBumpLuminance, intConstant(static_cast<int32_t>(stage - 1)));
				const Id scale = ext(Glsl450::FClamp, m_float, {
					m_module.op(Op::FAdd, m_float, {
						m_module.op(Op::FMul, m_float, {component(m_bumpOffset, 2), component(luminance, 0)}),
						component(luminance, 1)
					}),
					zero,
					floatConstant(1.0f)
				});
				texture = withRgb(texture, m_module.op(Op::VectorTimesScalar, m_vec3, {rgb(texture), scale}));
			}
		}
		if (bump(key.colorOperation))
		{
			m_bumpOffset = rgb(texture);
			return;
		}
		const auto &c = key.colorArguments;
		const Id a1 = argument(c[1], false, texture);
		const Id colour = colourOperation(key.colorOperation, rgb(a1), rgb(argument(c[2], false, texture)), a1);
		Id alpha = component(m_current, 3);
		if (key.alphaOperation != StageOperation::Disable)
		{
			const auto &a = key.alphaArguments;
			alpha = alphaOperation(key.alphaOperation, component(argument(a[1], true, texture), 3),
				component(argument(a[2], true, texture), 3));
		}
		const Id result = vec4(component(colour, 0), component(colour, 1), component(colour, 2), alpha);
		m_current = ext(Glsl450::FClamp, m_vec4, {result, splatConstant(0.0f), splatConstant(1.0f)});
	}

	const FixedPixelKey &m_key;
	Id m_vec3 = 0, m_fragCoord = 0, m_colourOutput = 0, m_samplerType = 0;
	Id m_diffuse = 0, m_specular = 0, m_current = 0, m_bumpOffset = 0;
	std::map<uint32_t, Id> m_inputs, m_samplers;
	std::vector<Id> m_interfaceIds;
};

constexpr uint32_t positionLocation = 0;
constexpr uint32_t normalLocation = 1;
constexpr uint32_t diffuseLocation = 2;
constexpr uint32_t specularLocation = 3;
constexpr uint32_t texcoordLocation = 4;

class FixedVertexWriter : private WriterBase
{
public:
	FixedVertexWriter(const FixedVertexKey &key, const InstanceRegisters &instance) : m_key(key), m_instanceRegisters(instance)
	{
		for (uint32_t index = 0; index < FixedRegister::vertexCount; ++index)
			m_selected.instanceRegisters.set(index, instance.floats.test(index));
		m_selected.instanceSlots = static_cast<uint32_t>(m_selected.instanceRegisters.count());
		m_selected.skinned = instance.skinned;
		m_selected.instanceStorage = instance.storage || instance.skinned;
	}

	std::vector<uint32_t> run()
	{
		const bool screen = m_key.position == PositionKind::Screen;
		check(screen);
		types();
		m_vec3 = m_module.typeVector(m_float, 3);
		m_module.capability(Capability::Shader);
		if (m_key.clipPlanes)
			m_module.capability(Capability::ClipDistance);
		uniformBlock(false, FixedRegister::vertexCount, 0, m_key.clipPlanes);
		interface();
		const Id voidType = m_module.typeVoid();
		const Id main = m_module.beginFunction(voidType, m_module.typeFunction(voidType, {}));
		m_module.label();
		if (m_selected.instanceRecordSlots())
			m_instanceIndex = m_selected.instanceStorage ? load(m_builtinInstance, m_uint) :
				m_module.op(Op::ConvertFToU, m_uint, {component(input(instanceIndexLocation), 0)});
		const Id position = input(positionLocation);
		m_diffuse = m_key.diffuse ? input(diffuseLocation) : splatConstant(1.0f);
		m_specular = m_key.specular ? input(specularLocation) : splatConstant(0.0f);
		if (screen)
			screenPosition(position);
		else
			objectPosition(position);
		lighting();
		for (uint32_t stage = 0; stage < fixedStageCount; ++stage)
			texcoord(stage, screen);
		fog(screen);
		m_module.opVoid(Op::Return);
		m_module.endFunction();
		m_module.entryPoint(ExecutionModel::Vertex, main, "main", m_interfaceIds);
		return m_module.words();
	}

private:
	void check(bool screen) const
	{
		if (screen && m_key.lighting)
			throw Unsupported("fixed function lighting with pretransformed vertices");
		if (m_selected.skinned && (screen || m_key.texcoordSizes[6] || m_key.texcoordSizes[7]))
			throw Unsupported("fixed function vertex layout cannot use the skin inputs");
		if (m_key.pointSize)
			throw Unsupported("fixed function point size");
		if (m_key.specular)
			throw Unsupported("fixed function specular vertex colours");
		if (m_key.rangeFog)
			throw Unsupported("fixed function range fog");
		for (const auto size : m_key.texcoordSizes)
			if (size > 4)
				throw Unsupported("fixed function texture coordinate sets wider than four");
		if (m_key.lighting)
			for (const auto light : m_key.lights)
				if (light != LightKind::None && light != LightKind::Directional && light != LightKind::Point && light != LightKind::Spot)
					throw Unsupported("fixed function light kind");
		for (const auto &stage : m_key.stages)
		{
			if (stage.transformCount > 4 || stage.index >= fixedTexcoordSetCount)
				throw Unsupported("fixed function texture stage out of range");
			if (stage.projected)
				throw Unsupported("fixed function projected texture coordinates");
			if (stage.source == TexcoordSource::CameraNormal || stage.source == TexcoordSource::SphereMap)
				throw Unsupported("fixed function camera normal and sphere map texture coordinates");
		}
	}

	void interface()
	{
		const Id inputPointer = m_module.typePointer(StorageClass::Input, m_vec4);
		const auto addInput = [&](uint32_t location) {
			const Id id = m_module.globalVariable(inputPointer, StorageClass::Input);
			m_module.decorate(id, Decoration::Location, {location});
			m_inputs[location] = id;
			m_interfaceIds.push_back(id);
		};
		addInput(positionLocation);
		if (m_key.normal)
			addInput(normalLocation);
		if (m_key.diffuse)
			addInput(diffuseLocation);
		if (m_key.specular)
			addInput(specularLocation);
		if (m_selected.instanceRecordSlots())
		{
			if (m_selected.instanceStorage)
				m_builtinInstance = instanceInput(m_interfaceIds);
			else
				addInput(instanceIndexLocation);
			instanceBlock(false, m_instanceRegisters.blockRegisters, m_selected.instanceStorage);
		}
		if (m_selected.skinned)
			skinInterface(m_interfaceIds);
		for (uint32_t set = 0; set < fixedTexcoordSetCount; ++set)
			if (m_key.texcoordSizes[set])
				addInput(texcoordLocation + set);
		m_perVertex = perVertexOutput(m_key.clipPlanes);
		m_interfaceIds.push_back(m_perVertex);
		const Id outputPointer = m_module.typePointer(StorageClass::Output, m_vec4);
		for (uint32_t location = 0; location < fixedVaryingCount; ++location)
		{
			const Id id = m_module.globalVariable(outputPointer, StorageClass::Output);
			m_module.decorate(id, Decoration::Location, {location});
			m_outputs[location] = id;
			m_interfaceIds.push_back(id);
		}
	}

	Id input(uint32_t location)
	{
		const Id value = load(m_inputs.at(location), m_vec4);
		if (m_selected.skinned && (location == positionLocation || location == normalLocation))
			return skinInput(value, location == positionLocation ? UsagePosition : UsageNormal, 0,
				m_instanceIndex, m_selected.instanceRecordSlots());
		return value;
	}

	Id branchSelect(Id condition, Id type, const std::function<Id()> &whenTrue, const std::function<Id()> &whenFalse)
	{
		const Id variable = m_module.localVariable(m_module.typePointer(StorageClass::Function, type));
		const Id taken = m_module.newId(), other = m_module.newId(), merge = m_module.newId();
		m_module.selection(condition, taken, other, merge);
		m_module.label(taken);
		store(variable, whenTrue());
		m_module.opVoid(Op::Branch, {merge});
		m_module.label(other);
		store(variable, whenFalse());
		m_module.opVoid(Op::Branch, {merge});
		m_module.label(merge);
		return load(variable, type);
	}

	Id reg(uint32_t index)
	{
		if (m_selected.instanceRegisters.test(index))
			return instanceRegister(m_instanceIndex, m_selected.instanceRecordSlots(), m_selected.instanceSlot(index));
		return uniformRegister(m_memberC, intConstant(static_cast<int32_t>(index)));
	}
	Id xyz(Id value) { return m_module.op(Op::VectorShuffle, m_vec3, {value, value, 0, 1, 2}); }
	Id dot(Id a, Id b) { return m_module.op(Op::Dot, m_float, {a, b}); }
	Id transform(Id vector, uint32_t first)
	{
		const Id x = dot(vector, reg(first));
		const Id y = dot(vector, reg(first + 1));
		const Id z = dot(vector, reg(first + 2));
		const Id w = dot(vector, reg(first + 3));
		return vec4(x, y, z, w);
	}
	Id clampUnit(Id value, Id type)
	{
		if (type == m_float)
			return ext(Glsl450::FClamp, m_float, {value, floatConstant(0.0f), floatConstant(1.0f)});
		return ext(Glsl450::FClamp, type, {value, splatConstant(0.0f), splatConstant(1.0f)});
	}
	Id withComponent(Id vector, uint32_t index, Id value)
	{
		return m_module.op(Op::CompositeInsert, m_vec4, {value, vector, index});
	}
	Id vec3Constant(float x, float y, float z)
	{
		return m_module.constantComposite(m_vec3, {floatConstant(x), floatConstant(y), floatConstant(z)});
	}

	void screenPosition(Id position)
	{
		const Id positionW = component(position, 3);
		const Id w = branchSelect(m_module.op(Op::FOrdEqual, m_bool, {positionW, floatConstant(0.0f)}), m_float,
			[&] { return floatConstant(1.0f); },
			[&] { return m_module.op(Op::FDiv, m_float, {floatConstant(1.0f), positionW}); });
		m_eye = vec4(component(position, 0), component(position, 1), component(position, 2), floatConstant(1.0f));
		m_normal = vec3Constant(0.0f, 0.0f, 1.0f);
		const Id viewportRegister = reg(FixedRegister::viewport);
		const auto viewport = [&](uint32_t index) { return component(viewportRegister, index); };
		const Id x = m_module.op(Op::FSub, m_float, {m_module.op(Op::FMul, m_float,
			{m_module.op(Op::FSub, m_float, {component(position, 0), viewport(0)}), viewport(2)}), floatConstant(1.0f)});
		const Id y = m_module.op(Op::FSub, m_float, {floatConstant(1.0f), m_module.op(Op::FMul, m_float,
			{m_module.op(Op::FSub, m_float, {component(position, 1), viewport(1)}), viewport(3)})});
		const Id vec2 = m_module.typeVector(m_float, 2);
		const Id ndcVariable = m_module.localVariable(m_module.typePointer(StorageClass::Function, vec2));
		store(ndcVariable, m_module.op(Op::CompositeConstruct, vec2, {x, y}));
		const Id ndc = m_module.op(Op::VectorTimesScalar, vec2, {load(ndcVariable, vec2), w});
		const Id clip = vec4(component(ndc, 0), component(ndc, 1), m_module.op(Op::FMul, m_float, {component(position, 2), w}), w);
		storePosition(m_perVertex, clip, false);
	}

	void objectPosition(Id loaded)
	{
		const Id position = withComponent(loaded, 3, floatConstant(1.0f));
		m_eye = transform(position, FixedRegister::worldView);
		if (m_key.normal)
		{
			const Id normal = xyz(input(normalLocation));
			const Id transformed = m_module.op(Op::CompositeConstruct, m_vec3,
				{dot(normal, xyz(reg(FixedRegister::normalMatrix))), dot(normal, xyz(reg(FixedRegister::normalMatrix + 1))),
					dot(normal, xyz(reg(FixedRegister::normalMatrix + 2)))});
			m_normal = transformed;
			if (m_key.normalizeNormals)
				m_normal = branchSelect(m_module.op(Op::FOrdGreaterThan, m_bool,
					{ext(Glsl450::Length, m_float, {transformed}), floatConstant(0.0f)}), m_vec3,
					[&] { return ext(Glsl450::Normalize, m_vec3, {transformed}); }, [&] { return transformed; });
		}
		else
			m_normal = vec3Constant(0.0f, 0.0f, 0.0f);
		storePosition(m_perVertex, transform(m_eye, FixedRegister::projection), m_key.clipPlanes);
	}

	Id materialValue(MaterialSource source, uint32_t materialRegister)
	{
		if (!m_key.colorVertex)
			return reg(materialRegister);
		if (source == MaterialSource::Color1 && m_key.diffuse)
			return input(diffuseLocation);
		if (source == MaterialSource::Color2 && m_key.specular)
			return input(specularLocation);
		return reg(materialRegister);
	}

	void lighting()
	{
		if (!m_key.lighting)
		{
			store(m_outputs.at(varyingColor), m_diffuse);
			store(m_outputs.at(varyingColor + 1), m_specular);
			return;
		}
		Id ambientSum = splatConstant(0.0f), diffuseSum = splatConstant(0.0f), specularSum = splatConstant(0.0f);
		Id toViewer = 0;
		if (m_key.specularEnable)
			toViewer = m_key.localViewer ? ext(Glsl450::Normalize, m_vec3, {xyz(m_eye)}) : vec3Constant(0.0f, 0.0f, 1.0f);
		for (uint32_t index = 0; index < fixedLightCount; ++index)
		{
			const LightKind kind = m_key.lights[index];
			if (kind == LightKind::None)
				continue;
			const uint32_t base = FixedRegister::light + index * FixedRegister::lightRegisters;
			const Id direction = xyz(reg(base + FixedLight::direction));
			Id toLight = 0;
			Id attenuation = 0;
			if (kind == LightKind::Directional)
			{
				toLight = ext(Glsl450::Normalize, m_vec3, {m_module.op(Op::FNegate, m_vec3, {direction})});
				attenuation = floatConstant(1.0f);
			}
			else
			{
				const Id factors = reg(base + FixedLight::attenuation);
				const Id delta = m_module.op(Op::FSub, m_vec3, {xyz(reg(base + FixedLight::position)), xyz(m_eye)});
				const Id distance = ext(Glsl450::Length, m_float, {delta});
				toLight = branchSelect(m_module.op(Op::FOrdGreaterThan, m_bool, {distance, floatConstant(0.0f)}), m_vec3,
					[&] { return m_module.op(Op::VectorTimesScalar, m_vec3, {delta, m_module.op(Op::FDiv, m_float, {floatConstant(1.0f), distance})}); },
					[&] { return vec3Constant(0.0f, 0.0f, 0.0f); });
				const Id quad = m_module.op(Op::FAdd, m_float,
					{component(factors, 2), m_module.op(Op::FMul, m_float, {distance, component(factors, 3)})});
				const Id poly = m_module.op(Op::FAdd, m_float,
					{component(factors, 1), m_module.op(Op::FMul, m_float, {distance, quad})});
				const Id denom = ext(Glsl450::FMax, m_float, {poly, floatConstant(1.0e-30f)});
				attenuation = branchSelect(m_module.op(Op::FOrdGreaterThan, m_bool, {distance, component(factors, 0)}), m_float,
					[&] { return floatConstant(0.0f); },
					[&] { return m_module.op(Op::FDiv, m_float, {floatConstant(1.0f), denom}); });
				if (kind == LightKind::Spot)
				{
					const Id spot = reg(base + FixedLight::spot);
					const Id rho = dot(m_module.op(Op::FNegate, m_vec3, {toLight}), direction);
					const Id cone = branchSelect(m_module.op(Op::FOrdGreaterThan, m_bool, {rho, component(spot, 1)}), m_float,
						[&] { return floatConstant(1.0f); },
						[&] {
							return branchSelect(m_module.op(Op::FOrdLessThanEqual, m_bool, {rho, component(spot, 2)}), m_float,
								[&] { return floatConstant(0.0f); },
								[&] {
									const Id ratio = m_module.op(Op::FDiv, m_float,
										{m_module.op(Op::FSub, m_float, {rho, component(spot, 2)}),
											m_module.op(Op::FSub, m_float, {component(spot, 1), component(spot, 2)})});
									return clampUnit(ext(Glsl450::Pow, m_float, {ratio, component(spot, 0)}), m_float);
								});
						});
					attenuation = m_module.op(Op::FMul, m_float, {attenuation, cone});
				}
			}
			const Id facing = clampUnit(dot(m_normal, toLight), m_float);
			ambientSum = m_module.op(Op::FAdd, m_vec4,
				{ambientSum, m_module.op(Op::VectorTimesScalar, m_vec4, {reg(base + FixedLight::ambient), attenuation})});
			diffuseSum = m_module.op(Op::FAdd, m_vec4, {diffuseSum, m_module.op(Op::VectorTimesScalar, m_vec4,
				{reg(base + FixedLight::diffuse), m_module.op(Op::FMul, m_float, {facing, attenuation})})});
			if (m_key.specularEnable)
			{
				const Id halfway = ext(Glsl450::Normalize, m_vec3, {m_module.op(Op::FSub, m_vec3, {toLight, toViewer})});
				const Id highlight = clampUnit(dot(m_normal, halfway), m_float);
				const Id lit = m_module.op(Op::LogicalAnd, m_bool,
					{m_module.op(Op::FOrdGreaterThan, m_bool, {facing, floatConstant(0.0f)}),
						m_module.op(Op::FOrdGreaterThan, m_bool, {highlight, floatConstant(0.0f)})});
				const Id power = component(reg(FixedRegister::materialPower), 0);
				const Id added = m_module.op(Op::FAdd, m_vec4, {specularSum, m_module.op(Op::VectorTimesScalar, m_vec4,
					{reg(base + FixedLight::specular), m_module.op(Op::FMul, m_float,
						{ext(Glsl450::Pow, m_float, {highlight, power}), attenuation})})});
				specularSum = m_module.op(Op::Select, m_vec4, {splatBool(lit), added, specularSum});
			}
		}
		const Id materialDiffuse = materialValue(m_key.diffuseSource, FixedRegister::materialDiffuse);
		const Id materialAmbient = materialValue(m_key.ambientSource, FixedRegister::materialAmbient);
		const Id materialSpecular = materialValue(m_key.specularSource, FixedRegister::materialSpecular);
		const Id materialEmissive = materialValue(m_key.emissiveSource, FixedRegister::materialEmissive);
		const auto multiply = [&](Id a, Id b) { return m_module.op(Op::FMul, m_vec4, {a, b}); };
		const auto add = [&](Id a, Id b) { return m_module.op(Op::FAdd, m_vec4, {a, b}); };
		Id lit = add(add(add(materialEmissive, multiply(materialAmbient, reg(FixedRegister::globalAmbient))),
			multiply(materialAmbient, ambientSum)), multiply(materialDiffuse, diffuseSum));
		lit = withComponent(lit, 3, component(materialDiffuse, 3));
		store(m_outputs.at(varyingColor), clampUnit(lit, m_vec4));
		store(m_outputs.at(varyingColor + 1), clampUnit(multiply(materialSpecular, specularSum), m_vec4));
	}

	Id splatBool(Id value) { return m_module.op(Op::CompositeConstruct, m_bvec4, {value, value, value, value}); }

	void texcoord(uint32_t stage, bool screen)
	{
		const FixedVertexStage &key = m_key.stages[stage];
		const bool applyTransform = key.transformCount >= 2 && !screen;
		uint32_t count = key.transformCount;
		Id value = 0;
		switch (key.source)
		{
			case TexcoordSource::Vertex:
			{
				const uint32_t size = m_key.texcoordSizes[key.index];
				value = size ? input(texcoordLocation + key.index) : splatConstant(0.0f);
				if (applyTransform && size && size < 4)
					value = withComponent(value, 3, floatConstant(0.0f));
				if (applyTransform && size >= 1 && size < 4)
					value = withComponent(value, size, floatConstant(1.0f));
				else if (size && !applyTransform)
					count = size;
				break;
			}
			case TexcoordSource::CameraPosition:
				value = vec4(component(m_eye, 0), component(m_eye, 1), component(m_eye, 2), floatConstant(1.0f));
				break;
			default:
			{
				const Id reflected = ext(Glsl450::Reflect, m_vec3, {ext(Glsl450::Normalize, m_vec3, {xyz(m_eye)}), m_normal});
				value = vec4(component(reflected, 0), component(reflected, 1), component(reflected, 2), floatConstant(1.0f));
				break;
			}
		}
		if (key.source != TexcoordSource::Vertex && !applyTransform)
			count = 3;
		if (applyTransform)
			value = transform(value, FixedRegister::textureMatrix + 4 * stage);
		for (uint32_t i = count; i < 4; ++i)
			value = withComponent(value, i, floatConstant(0.0f));
		store(m_outputs.at(varyingTexcoord + stage), value);
	}

	void fog(bool screen)
	{
		Id factor = m_key.specular ? component(m_specular, 3) : floatConstant(1.0f);
		if (!screen)
		{
			const Id fog = fixedRegister(2);
			const Id mode = m_module.op(Op::ConvertFToS, m_int, {component(fog, 0)});
			const Id depth = ext(Glsl450::FAbs, m_float, {component(m_eye, 2)});
			const auto modeIs = [&](int32_t value) { return m_module.op(Op::IEqual, m_bool, {mode, intConstant(value)}); };
			const Id density = component(fog, 3);
			const Id exponential = ext(Glsl450::Exp, m_float,
				{m_module.op(Op::FMul, m_float, {m_module.op(Op::FNegate, m_float, {depth}), density})});
			factor = m_module.op(Op::Select, m_float, {modeIs(2), exponential, factor});
			const Id d = m_module.op(Op::FMul, m_float, {depth, density});
			const Id squared = ext(Glsl450::Exp, m_float, {m_module.op(Op::FMul, m_float, {m_module.op(Op::FNegate, m_float, {d}), d})});
			factor = m_module.op(Op::Select, m_float, {modeIs(3), squared, factor});
			const Id linear = clampUnit(m_module.op(Op::FDiv, m_float, {m_module.op(Op::FSub, m_float, {component(fog, 2), depth}),
				ext(Glsl450::FMax, m_float, {m_module.op(Op::FSub, m_float, {component(fog, 2), component(fog, 1)}),
					floatConstant(1.0e-6f)})}), m_float);
			factor = m_module.op(Op::Select, m_float, {modeIs(4), linear, factor});
		}
		store(m_outputs.at(varyingFog), vec4(factor, floatConstant(0.0f), floatConstant(0.0f), floatConstant(0.0f)));
	}

	const FixedVertexKey &m_key;
	const InstanceRegisters &m_instanceRegisters;
	Interface m_selected;
	Id m_instanceIndex = 0;
	Id m_builtinInstance = 0;
	Id m_vec3 = 0, m_perVertex = 0, m_eye = 0, m_normal = 0, m_diffuse = 0, m_specular = 0;
	std::map<uint32_t, Id> m_inputs, m_outputs;
	std::vector<Id> m_interfaceIds;
};

std::optional<std::vector<uint32_t>> guarded(const std::function<std::vector<uint32_t>()> &write, std::string &error)
{
	try
	{
		return write();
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

std::optional<std::vector<uint32_t>> writeFixedVertexSpirv(const FixedVertexKey &key, const InstanceRegisters &instance,
	std::string &error)
{
	return guarded([&] { return FixedVertexWriter(key, instance).run(); }, error);
}

std::optional<std::vector<uint32_t>> writeFixedPixelSpirv(const FixedPixelKey &key, std::string &error)
{
	return guarded([&] { return FixedPixelWriter(key).run(); }, error);
}

}
