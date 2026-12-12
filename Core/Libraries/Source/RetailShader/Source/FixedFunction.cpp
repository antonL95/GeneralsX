#include "RetailShader/FixedFunction.h"

#include "RetailShader/Glsl.h"
#include "RetailShader/SpirvWriter.h"

#include <map>
#include <set>
#include <stdexcept>

namespace RetailShader
{
namespace
{

constexpr uint32_t positionLocation = 0;
constexpr uint32_t normalLocation = 1;
constexpr uint32_t diffuseLocation = 2;
constexpr uint32_t specularLocation = 3;
constexpr uint32_t texcoordLocation = 4;
constexpr uint32_t legacyVaryingCount = varyingFog + 1;

std::string text(uint32_t value)
{
	return std::to_string(value);
}

std::string reg(uint32_t index)
{
	return "U.c[" + text(index) + "]";
}

const char *const component[4] = {"x", "y", "z", "w"};

class Hasher
{
public:
	void add(uint64_t value)
	{
		for (unsigned i = 0; i < 8; ++i)
		{
			m_hash ^= static_cast<uint8_t>(value >> (i * 8));
			m_hash *= 0x100000001b3ull;
		}
	}
	uint64_t value() const { return m_hash; }

private:
	uint64_t m_hash = 0xcbf29ce484222325ull;
};

class VertexGenerator
{
public:
	VertexGenerator(const FixedVertexKey &key, const InstanceRegisters &instance) : m_key(key), m_instance(instance)
	{
		for (uint32_t index = 0; index < FixedRegister::vertexCount; ++index)
			m_interface.instanceRegisters.set(index, instance.floats.test(index));
		m_interface.instanceSlots = static_cast<uint32_t>(m_interface.instanceRegisters.count());
		m_interface.skinned = instance.skinned;
		m_interface.instanceStorage = instance.storage || instance.skinned;
		m_interface.instanceIndex = m_interface.instanceRecordSlots() != 0;
	}

	Translation run()
	{
		const bool screen = m_key.position == PositionKind::Screen;
		if (screen && m_key.lighting)
			throw std::runtime_error("lighting with pretransformed vertices");
		if (m_interface.skinned && (screen || m_key.texcoordSizes[6] || m_key.texcoordSizes[7]))
			throw std::runtime_error("fixed function vertex layout cannot use the skin inputs");
		std::string out = "#version 450\n" + Glsl::uniformBlock(false, FixedRegister::vertexCount, 0, m_key.clipPlanes);
		addInput(out, positionLocation, screen ? UsagePositionT : UsagePosition, 0, "position");
		if (m_key.normal)
			addInput(out, normalLocation, UsageNormal, 0, "normal");
		if (m_key.diffuse)
			addInput(out, diffuseLocation, UsageColor, 0, "diffuse");
		if (m_key.specular)
			addInput(out, specularLocation, UsageColor, 1, "specular");
		for (uint32_t set = 0; set < fixedTexcoordSetCount; ++set)
		{
			if (m_key.texcoordSizes[set] > 4)
				throw std::runtime_error("texture coordinate set wider than four");
			if (m_key.texcoordSizes[set])
				addInput(out, texcoordLocation + set, UsageTexcoord, set, "texcoord" + text(set));
		}
		if (m_interface.instanceIndex)
		{
			if (!m_interface.instanceStorage)
				out += "layout(location = " + text(instanceIndexLocation) + ") in vec4 in_instance;\n";
			out += Glsl::instanceBlock(false, m_instance.blockRegisters, m_interface.instanceStorage) + "uint gx_instance;\n";
		}
		if (m_interface.skinned)
			out += Glsl::skinInputs() + Glsl::skinFunction(m_interface.instanceRecordSlots());
		out += "invariant gl_Position;\n";
		if (m_key.clipPlanes)
			out += Glsl::clipDistanceOutput();
		for (uint32_t location = 0; location < legacyVaryingCount; ++location)
		{
			out += "layout(location = " + text(location) + ") out vec4 out_l" + text(location) + ";\n";
			const uint32_t usage = location == varyingFog ? UsageFog : location >= varyingColor ? UsageColor : UsageTexcoord;
			const uint32_t index = location == varyingFog ? 0 : location >= varyingColor ? location - varyingColor : location;
			m_interface.varyings.push_back({location, usage, index});
		}
		out += "void main()\n{\n";
		if (m_interface.instanceIndex)
			out += m_interface.instanceStorage ? "\tgx_instance = uint(gl_InstanceIndex);\n" : "\tgx_instance = uint(in_instance.x);\n";
		out += "\tvec4 position = " +
			(m_interface.skinned ? Glsl::skinInput("in_position", UsagePosition, 0) : std::string("in_position")) + ";\n";
		out += "\tvec4 diffuse = " + std::string(m_key.diffuse ? "in_diffuse" : "vec4(1.0)") + ";\n";
		out += "\tvec4 specular = " + std::string(m_key.specular ? "in_specular" : "vec4(0.0)") + ";\n";
		if (screen)
			out += "\tfloat w = position.w == 0.0 ? 1.0 : 1.0 / position.w;\n"
				"\tvec4 eye = vec4(position.xyz, 1.0);\n"
				"\tvec3 normal = vec3(0.0, 0.0, 1.0);\n"
				"\tvec2 ndc = vec2((position.x - " + reg(FixedRegister::viewport) + ".x) * " + reg(FixedRegister::viewport) +
				".z - 1.0, 1.0 - (position.y - " + reg(FixedRegister::viewport) + ".y) * " + reg(FixedRegister::viewport) + ".w);\n"
				"\tgl_Position = vec4(ndc * w, position.z * w, w);\n";
		else
		{
			out += "\tposition.w = 1.0;\n\tvec4 eye = " + transform("position", FixedRegister::worldView) + ";\n";
			if (m_key.normal)
			{
				const std::string normal = m_interface.skinned ? "gx_normal" : "in_normal";
				if (m_interface.skinned)
					out += "\tvec4 gx_normal = " + Glsl::skinInput("in_normal", UsageNormal, 0) + ";\n";
				out += "\tvec3 normal = vec3(dot(" + normal + ".xyz, " + reg(FixedRegister::normalMatrix) + ".xyz), dot(" + normal + ".xyz, " +
					reg(FixedRegister::normalMatrix + 1) + ".xyz), dot(" + normal + ".xyz, " + reg(FixedRegister::normalMatrix + 2) +
					".xyz));\n";
				if (m_key.normalizeNormals)
					out += "\tnormal = length(normal) > 0.0 ? normalize(normal) : normal;\n";
			}
			else
				out += "\tvec3 normal = vec3(0.0);\n";
			out += "\tgl_Position = " + transform("eye", FixedRegister::projection) + ";\n";
			if (m_key.clipPlanes)
				out += Glsl::clipDistances("gl_Position");
		}
		out += lighting();
		for (uint32_t stage = 0; stage < fixedStageCount; ++stage)
			out += texcoord(stage, screen);
		out += fog(screen);
		if (m_key.pointSize)
			out += pointSize();
		out += "}\n";
		m_interface.pixel = false;
		m_interface.floatConstantsUsed = FixedRegister::vertexCount;
		return {out, {}, "main", m_interface};
	}

private:
	std::string reg(uint32_t index) const
	{
		if (!m_interface.instanceRegisters.test(index))
			return "U.c[" + text(index) + "]";
		return "I.regs[gx_instance * " + text(m_interface.instanceRecordSlots()) + "u + " + text(m_interface.instanceSlot(index)) + "u]";
	}

	std::string transform(const std::string &vector, uint32_t first) const
	{
		return "vec4(dot(" + vector + ", " + reg(first) + "), dot(" + vector + ", " + reg(first + 1) + "), dot(" + vector + ", " +
			reg(first + 2) + "), dot(" + vector + ", " + reg(first + 3) + "))";
	}

	void addInput(std::string &out, uint32_t location, uint32_t usage, uint32_t index, const std::string &name)
	{
		out += "layout(location = " + text(location) + ") in vec4 in_" + name + ";\n";
		m_interface.inputs.push_back({location, usage, index, true});
	}

	std::string materialValue(MaterialSource source, uint32_t materialRegister) const
	{
		if (!m_key.colorVertex)
			return reg(materialRegister);
		if (source == MaterialSource::Color1 && m_key.diffuse)
			return "in_diffuse";
		if (source == MaterialSource::Color2 && m_key.specular)
			return "in_specular";
		return reg(materialRegister);
	}

	std::string lighting() const
	{
		if (!m_key.lighting)
			return "\tout_l" + text(varyingColor) + " = diffuse;\n\tout_l" + text(varyingColor + 1) + " = specular;\n";
		std::string out = "\tvec4 ambientSum = vec4(0.0);\n\tvec4 diffuseSum = vec4(0.0);\n\tvec4 specularSum = vec4(0.0);\n";
		if (m_key.specularEnable)
			out += std::string("\tvec3 toViewer = ") + (m_key.localViewer ? "normalize(eye.xyz)" : "vec3(0.0, 0.0, 1.0)") + ";\n";
		for (uint32_t index = 0; index < fixedLightCount; ++index)
		{
			const LightKind kind = m_key.lights[index];
			if (kind == LightKind::None)
				continue;
			const uint32_t base = FixedRegister::light + index * FixedRegister::lightRegisters;
			const std::string direction = reg(base + FixedLight::direction) + ".xyz";
			out += "\t{\n";
			if (kind == LightKind::Directional)
				out += "\t\tvec3 toLight = normalize(-" + direction + ");\n\t\tfloat attenuation = 1.0;\n";
			else
			{
				const std::string factors = reg(base + FixedLight::attenuation);
				out += "\t\tvec3 delta = " + reg(base + FixedLight::position) + ".xyz - eye.xyz;\n"
					"\t\tfloat distance = length(delta);\n"
					"\t\tvec3 toLight = distance > 0.0 ? delta / distance : vec3(0.0);\n"
					"\t\tfloat attenuation = distance > " + factors + ".x ? 0.0 : 1.0 / max(" + factors + ".y + distance * (" + factors +
					".z + distance * " + factors + ".w), 1.0e-30);\n";
				if (kind == LightKind::Spot)
				{
					const std::string spot = reg(base + FixedLight::spot);
					out += "\t\tfloat rho = dot(-toLight, " + direction + ");\n"
						"\t\tfloat cone = rho > " + spot + ".y ? 1.0 : (rho <= " + spot + ".z ? 0.0 : clamp(pow((rho - " + spot +
						".z) / (" + spot + ".y - " + spot + ".z), " + spot + ".x), 0.0, 1.0));\n"
						"\t\tattenuation *= cone;\n";
				}
			}
			out += "\t\tfloat facing = clamp(dot(normal, toLight), 0.0, 1.0);\n"
				"\t\tambientSum += " + reg(base + FixedLight::ambient) + " * attenuation;\n"
				"\t\tdiffuseSum += " + reg(base + FixedLight::diffuse) + " * (facing * attenuation);\n";
			if (m_key.specularEnable)
				out += "\t\tvec3 halfway = normalize(toLight - toViewer);\n"
					"\t\tfloat highlight = clamp(dot(normal, halfway), 0.0, 1.0);\n"
					"\t\tif (facing > 0.0 && highlight > 0.0)\n"
					"\t\t\tspecularSum += " + reg(base + FixedLight::specular) + " * (pow(highlight, " +
					reg(FixedRegister::materialPower) + ".x) * attenuation);\n";
			out += "\t}\n";
		}
		const std::string materialDiffuse = materialValue(m_key.diffuseSource, FixedRegister::materialDiffuse);
		const std::string materialAmbient = materialValue(m_key.ambientSource, FixedRegister::materialAmbient);
		const std::string materialSpecular = materialValue(m_key.specularSource, FixedRegister::materialSpecular);
		const std::string materialEmissive = materialValue(m_key.emissiveSource, FixedRegister::materialEmissive);
		out += "\tvec4 lit = " + materialEmissive + " + " + materialAmbient + " * " + reg(FixedRegister::globalAmbient) + " + " +
			materialAmbient + " * ambientSum + " + materialDiffuse + " * diffuseSum;\n"
			"\tlit.w = " + materialDiffuse + ".w;\n"
			"\tout_l" + text(varyingColor) + " = clamp(lit, 0.0, 1.0);\n"
			"\tout_l" + text(varyingColor + 1) + " = clamp(" + materialSpecular + " * specularSum, 0.0, 1.0);\n";
		return out;
	}

	std::string texcoord(uint32_t stage, bool screen) const
	{
		const FixedVertexStage &key = m_key.stages[stage];
		if (key.transformCount > 4 || key.index >= fixedTexcoordSetCount)
			throw std::runtime_error("texture stage " + text(stage) + " out of range");
		const std::string name = "t" + text(stage);
		const bool applyTransform = key.transformCount >= 2 && !screen;
		uint32_t count = key.transformCount;
		std::string out = "\tvec4 " + name + ";\n";
		switch (key.source)
		{
			case TexcoordSource::Vertex:
			{
				const uint32_t size = m_key.texcoordSizes[key.index];
				out += "\t" + name + " = " + (size ? "in_texcoord" + text(key.index) : std::string("vec4(0.0)")) + ";\n";
				if (applyTransform && size && size < 4)
					out += "\t" + name + ".w = 0.0;\n";
				if (applyTransform && size >= 1 && size < 4)
					out += "\t" + name + "." + component[size] + " = 1.0;\n";
				else if (size && !applyTransform)
					count = size;
				break;
			}
			case TexcoordSource::CameraNormal:
				out += "\t" + name + " = vec4(normal, 1.0);\n";
				break;
			case TexcoordSource::CameraPosition:
				out += "\t" + name + " = vec4(eye.xyz, 1.0);\n";
				break;
			case TexcoordSource::CameraReflection:
				out += "\t" + name + " = vec4(reflect(normalize(eye.xyz), normal), 1.0);\n";
				break;
			case TexcoordSource::SphereMap:
				out += "\t{\n\t\tvec3 r = reflect(normalize(eye.xyz), normal);\n\t\tfloat m = 2.0 * length(r + vec3(0.0, 0.0, 1.0));\n"
					"\t\t" + name + " = vec4(r.xy / m + 0.5, 0.0, 1.0);\n\t}\n";
				break;
		}
		if (key.source != TexcoordSource::Vertex && key.source != TexcoordSource::SphereMap && !applyTransform)
			count = 3;
		if (key.source == TexcoordSource::SphereMap && !applyTransform)
			count = 4;
		if (applyTransform)
			out += "\t" + name + " = " + transform(name, FixedRegister::textureMatrix + 4 * stage) + ";\n";
		const uint32_t projectIndex = count != 0 ? count - 1 : 4;
		const bool project = key.projected && projectIndex < 4 && !(key.source != TexcoordSource::Vertex && !applyTransform);
		if (project)
			out += "\t" + name + ".w = " + name + "." + component[projectIndex] + ";\n";
		const uint32_t total = project ? 3 : 4;
		for (uint32_t i = count; i < total; ++i)
			out += "\t" + name + "." + component[i] + " = 0.0;\n";
		out += "\tout_l" + text(varyingTexcoord + stage) + " = " + name + ";\n";
		return out;
	}

	std::string fog(bool screen) const
	{
		std::string out = "\tfloat fogFactor = " + std::string(m_key.specular ? "specular.w" : "1.0") + ";\n";
		if (!screen)
		{
			out += "\t{\n\t\tint mode = int(U.fog.x);\n\t\tfloat depth = " +
				std::string(m_key.rangeFog ? "length(eye.xyz)" : "abs(eye.z)") + ";\n"
				"\t\tif (mode == 2) fogFactor = exp(-depth * U.fog.w);\n"
				"\t\tif (mode == 3) { float d = depth * U.fog.w; fogFactor = exp(-d * d); }\n"
				"\t\tif (mode == 4) fogFactor = clamp((U.fog.z - depth) / max(U.fog.z - U.fog.y, 1.0e-6), 0.0, 1.0);\n\t}\n";
		}
		return out + "\tout_l" + text(varyingFog) + " = vec4(fogFactor, 0.0, 0.0, 0.0);\n";
	}

	std::string pointSize() const
	{
		const std::string size = reg(FixedRegister::pointSize), scale = reg(FixedRegister::pointScale);
		std::string value = size + ".x";
		if (m_key.pointScale)
		{
			const std::string distance = m_key.position == PositionKind::Screen ? "1.0" : "length(eye.xyz)";
			value = scale + ".w * " + size + ".x * inversesqrt(max(" + scale + ".x + " + distance + " * (" + scale + ".y + " +
				distance + " * " + scale + ".z), 1.0e-30))";
		}
		return "\tgl_PointSize = clamp(" + value + ", " + size + ".y, " + size + ".z);\n";
	}

	const FixedVertexKey &m_key;
	const InstanceRegisters &m_instance;
	Interface m_interface;
};

class PixelGenerator
{
public:
	explicit PixelGenerator(const FixedPixelKey &key) : m_key(key) {}

	Translation run()
	{
		uint32_t stageCount = 0;
		while (stageCount < fixedStageCount && m_key.stages[stageCount].colorOperation != StageOperation::Disable)
			++stageCount;
		std::string body = "\tvec4 diffuse = in_l" + text(varyingColor) + ";\n\tvec4 specular = in_l" + text(varyingColor + 1) +
			";\n\tvec4 current = diffuse;\n\tvec4 temp = vec4(0.0);\n";
		for (uint32_t stage = 0; stage < stageCount; ++stage)
			body += stageCode(stage);
		if (m_key.specularAdd)
			body += "\tcurrent.xyz = clamp(current.xyz + specular.xyz, 0.0, 1.0);\n";
		body += "\tcurrent.xyz = mix(U.fogColor.xyz, current.xyz, d_fog_factor(in_l" + text(varyingFog) +
			".x, 1.0 / gl_FragCoord.w, 0));\n"
			"\tif (!d_alpha_pass(current.w, 0)) discard;\n"
			"\tout_c0 = current;\n";
		std::string out = "#version 450\n" + Glsl::uniformBlock(true, FixedRegister::pixelCount, 0) + Glsl::alphaTestFunction() +
			Glsl::fogFactorFunction();
		for (uint32_t location = 0; location < legacyVaryingCount; ++location)
			if (location >= varyingColor || m_coordinates.count(location))
				out += "layout(location = " + text(location) + ") in vec4 in_l" + text(location) + ";\n";
		for (const auto &[slot, kind] : m_samplers)
		{
			out += "layout(set = 0, binding = " + text(glslPixelTextureBinding + slot) + ") uniform " +
				Glsl::samplerType(static_cast<uint8_t>(kind)) + " smp" + text(slot) + ";\n";
			m_interface.textures.push_back({slot, kind, false});
		}
		out += "layout(location = 0) out vec4 out_c0;\nvoid main()\n{\n" + body + "}\n";
		m_interface.pixel = true;
		m_interface.floatConstantsUsed = FixedRegister::pixelCount;
		m_interface.discards = true;
		return {out, {}, "main", m_interface};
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

	std::string argument(uint8_t value, bool alpha) const
	{
		std::string base;
		switch (value & StageArgument::SelectMask)
		{
			case StageArgument::Diffuse: base = "diffuse"; break;
			case StageArgument::Current: base = "current"; break;
			case StageArgument::Texture: base = "tex"; break;
			case StageArgument::Factor: base = reg(FixedRegister::textureFactor); break;
			case StageArgument::Specular: base = "specular"; break;
			case StageArgument::Temp: base = "temp"; break;
			default: throw std::runtime_error("stage argument " + text(value));
		}
		if (value & StageArgument::AlphaReplicate || alpha)
			base = "vec4(" + base + ".w)";
		if (value & StageArgument::Complement)
			base = "(vec4(1.0) - " + base + ")";
		return base;
	}

	std::string operation(StageOperation op, const std::string &a0, const std::string &a1, const std::string &a2,
		const std::string &part, bool alpha) const
	{
		const std::string x0 = a0 + part, x1 = a1 + part, x2 = a2 + part;
		switch (op)
		{
			case StageOperation::SelectArg1: return x1;
			case StageOperation::SelectArg2: return x2;
			case StageOperation::Modulate: return x1 + " * " + x2;
			case StageOperation::Modulate2x: return "2.0 * " + x1 + " * " + x2;
			case StageOperation::Modulate4x: return "4.0 * " + x1 + " * " + x2;
			case StageOperation::Add: return x1 + " + " + x2;
			case StageOperation::AddSigned: return x1 + " + " + x2 + " - 0.5";
			case StageOperation::AddSigned2x: return "2.0 * (" + x1 + " + " + x2 + " - 0.5)";
			case StageOperation::Subtract: return x1 + " - " + x2;
			case StageOperation::AddSmooth: return x1 + " + " + x2 + " - " + x1 + " * " + x2;
			case StageOperation::BlendDiffuseAlpha: return "mix(" + x2 + ", " + x1 + ", diffuse.w)";
			case StageOperation::BlendTextureAlpha: return "mix(" + x2 + ", " + x1 + ", tex.w)";
			case StageOperation::BlendFactorAlpha: return "mix(" + x2 + ", " + x1 + ", " + reg(FixedRegister::textureFactor) + ".w)";
			case StageOperation::BlendTextureAlphaPremultiplied: return x1 + " + " + x2 + " * (1.0 - tex.w)";
			case StageOperation::BlendCurrentAlpha: return "mix(" + x2 + ", " + x1 + ", current.w)";
			case StageOperation::MultiplyAdd: return x0 + " + " + x1 + " * " + x2;
			case StageOperation::Lerp: return "mix(" + x2 + ", " + x1 + ", " + x0 + ")";
			case StageOperation::DotProduct3: break;
			default: break;
		}
		if (!alpha)
			switch (op)
			{
				case StageOperation::ModulateAlphaAddColor: return x1 + " + " + a1 + ".w * " + x2;
				case StageOperation::ModulateColorAddAlpha: return x1 + " * " + x2 + " + " + a1 + ".w";
				case StageOperation::ModulateInverseAlphaAddColor: return "(1.0 - " + a1 + ".w) * " + x2 + " + " + x1;
				case StageOperation::ModulateInverseColorAddAlpha: return "(1.0 - " + x1 + ") * " + x2 + " + " + a1 + ".w";
				default: break;
			}
		throw std::runtime_error("stage operation " + text(static_cast<uint32_t>(op)) + (alpha ? " on alpha" : " on colour"));
	}

	std::string stageCode(uint32_t stage)
	{
		const FixedPixelStage &key = m_key.stages[stage];
		if (key.colorOperation == StageOperation::Premodulate || key.alphaOperation == StageOperation::Premodulate)
			throw std::runtime_error("premodulate is not supported");
		const bool alphaEnabled = key.alphaOperation != StageOperation::Disable;
		const bool sampled = usesTexture(key.colorOperation, key.colorArguments) ||
			(alphaEnabled && usesTexture(key.alphaOperation, key.alphaArguments));
		const bool bumped = stage > 0 && bump(m_key.stages[stage - 1].colorOperation);
		std::string out = key.textureBound ? "\t{\n\t\tvec4 tex = vec4(1.0);\n" :
			"\t{\n\t\tvec4 tex = vec4(0.0, 0.0, 0.0, 1.0);\n";
		if (key.textureBound && (sampled || bump(key.colorOperation)))
		{
			m_samplers[stage] = key.texture;
			std::string coordinate;
			if (m_key.pointSprite)
				coordinate = "vec4(gl_PointCoord, 0.0, 1.0)";
			else
			{
				m_coordinates.insert(varyingTexcoord + stage);
				coordinate = "in_l" + text(varyingTexcoord + stage);
			}
			out += "\t\tvec4 coordinate = " + coordinate + ";\n";
			if (bumped)
			{
				m_interface.usesBumpMatrices = true;
				const std::string matrix = "U.bumpMatrix[" + text(stage - 1) + "]";
				out += "\t\tcoordinate.xy += vec2(" + matrix + ".x * bumpOffset.x + " + matrix + ".z * bumpOffset.y, " + matrix +
					".y * bumpOffset.x + " + matrix + ".w * bumpOffset.y);\n";
			}
			if (key.projected)
				out += "\t\tcoordinate.xyz /= coordinate.w;\n";
			const std::string swizzle = key.texture == TextureKind::Texture2D ? ".xy" : ".xyz";
			out += "\t\ttex = texture(smp" + text(stage) + ", coordinate" + swizzle + ");\n";
			if (bumped && m_key.stages[stage - 1].colorOperation == StageOperation::BumpEnvMapLuminance)
				out += "\t\ttex.xyz *= clamp(bumpOffset.z * U.bumpLuminance[" + text(stage - 1) + "].x + U.bumpLuminance[" +
					text(stage - 1) + "].y, 0.0, 1.0);\n";
		}
		if (bump(key.colorOperation))
		{
			if (stage + 1 >= fixedStageCount || m_key.stages[stage + 1].colorOperation == StageOperation::Disable)
				throw std::runtime_error("bump stage without a following stage");
			out += "\t\tbumpOffset = tex.xyz;\n\t}\n";
			m_declareBump = true;
			return out;
		}
		const auto &c = key.colorArguments;
		std::string result;
		if (key.colorOperation == StageOperation::DotProduct3)
			result = "vec4(clamp(dot(" + argument(c[1], false) + ".xyz * 2.0 - 1.0, " + argument(c[2], false) +
				".xyz * 2.0 - 1.0), 0.0, 1.0))";
		else
		{
			std::string alphaValue = "current.w";
			if (alphaEnabled)
			{
				const auto &a = key.alphaArguments;
				if (key.alphaOperation == StageOperation::DotProduct3)
					alphaValue = "clamp(dot(" + argument(a[1], false) + ".xyz * 2.0 - 1.0, " + argument(a[2], false) +
						".xyz * 2.0 - 1.0), 0.0, 1.0)";
				else
					alphaValue = operation(key.alphaOperation, argument(a[0], true), argument(a[1], true), argument(a[2], true), ".w", true);
			}
			result = "vec4(" + operation(key.colorOperation, argument(c[0], false), argument(c[1], false), argument(c[2], false),
				".xyz", false) + ", " + alphaValue + ")";
		}
		out += "\t\t" + std::string(key.resultTemp ? "temp" : "current") + " = clamp(" + result + ", 0.0, 1.0);\n\t}\n";
		return out;
	}

	const FixedPixelKey &m_key;
	Interface m_interface;
	std::map<uint32_t, TextureKind> m_samplers;
	std::set<uint32_t> m_coordinates;
	bool m_declareBump = false;

public:
	bool declaresBump() const { return m_declareBump; }
};

void addStage(Hasher &hasher, const FixedVertexStage &stage)
{
	hasher.add(static_cast<uint64_t>(stage.source) | uint64_t(stage.index) << 8 | uint64_t(stage.transformCount) << 16 |
		uint64_t(stage.projected) << 24);
}

void addStage(Hasher &hasher, const FixedPixelStage &stage)
{
	uint64_t value = static_cast<uint64_t>(stage.colorOperation) | static_cast<uint64_t>(stage.alphaOperation) << 8 |
		uint64_t(stage.resultTemp) << 16 | static_cast<uint64_t>(stage.texture) << 24 | uint64_t(stage.projected) << 32 |
		uint64_t(!stage.textureBound) << 33;
	hasher.add(value);
	for (unsigned i = 0; i < 3; ++i)
		hasher.add(uint64_t(stage.colorArguments[i]) | uint64_t(stage.alphaArguments[i]) << 8);
}

}

uint64_t fixedKeyHash(const FixedVertexKey &key)
{
	Hasher hasher;
	hasher.add(0x4656);
	hasher.add(static_cast<uint64_t>(key.position) | uint64_t(key.normal) << 8 | uint64_t(key.diffuse) << 9 |
		uint64_t(key.specular) << 10 | uint64_t(key.lighting) << 11 | uint64_t(key.localViewer) << 12 |
		uint64_t(key.normalizeNormals) << 13 | uint64_t(key.specularEnable) << 14 | uint64_t(key.colorVertex) << 15 |
		uint64_t(key.rangeFog) << 16 | uint64_t(key.pointSize) << 17 | uint64_t(key.pointScale) << 18 | uint64_t(key.clipPlanes) << 19 |
		static_cast<uint64_t>(key.diffuseSource) << 24 | static_cast<uint64_t>(key.ambientSource) << 28 |
		static_cast<uint64_t>(key.specularSource) << 32 | static_cast<uint64_t>(key.emissiveSource) << 36);
	for (const auto size : key.texcoordSizes)
		hasher.add(size);
	for (const auto light : key.lights)
		hasher.add(static_cast<uint64_t>(light));
	for (const auto &stage : key.stages)
		addStage(hasher, stage);
	return hasher.value();
}

uint64_t fixedKeyHash(const FixedPixelKey &key)
{
	Hasher hasher;
	hasher.add(0x4650);
	hasher.add(uint64_t(key.specularAdd) | uint64_t(key.pointSprite) << 1);
	for (const auto &stage : key.stages)
		addStage(hasher, stage);
	return hasher.value();
}

std::optional<Translation> fixedVertexShader(const FixedVertexKey &key, std::string &error, const Options &options)
{
	try
	{
		auto translation = VertexGenerator(key, options.instance).run();
		if (options.spirvWriter == SpirvWriter::Own)
		{
			auto words = writeFixedVertexSpirv(key, options.instance, error);
			if (!words)
				return std::nullopt;
			translation.spirv = std::move(*words);
		}
		return translation;
	}
	catch (const std::exception &failure)
	{
		error = failure.what();
		return std::nullopt;
	}
}

std::optional<Translation> fixedPixelShader(const FixedPixelKey &key, std::string &error, const Options &options)
{
	try
	{
		PixelGenerator generator(key);
		auto translation = generator.run();
		if (generator.declaresBump())
			translation.text.insert(translation.text.find("\tvec4 diffuse"), "\tvec3 bumpOffset = vec3(0.0);\n");
		if (options.spirvWriter == SpirvWriter::Own)
		{
			auto words = writeFixedPixelSpirv(key, error);
			if (!words)
				return std::nullopt;
			translation.spirv = std::move(*words);
		}
		return translation;
	}
	catch (const std::exception &failure)
	{
		error = failure.what();
		return std::nullopt;
	}
}

void setTransposed(Constants &constants, uint32_t first, const float (&matrix)[4][4])
{
	for (unsigned column = 0; column < 4; ++column)
		for (unsigned row = 0; row < 4; ++row)
			constants.c[first + column][row] = matrix[row][column];
}

}
