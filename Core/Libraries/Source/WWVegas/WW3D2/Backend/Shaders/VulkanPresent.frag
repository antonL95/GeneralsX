#version 450

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;

layout(set = 0, binding = 0) uniform sampler2D source;
layout(set = 0, binding = 1) uniform sampler2D ramp;

layout(push_constant) uniform PresentConstants
{
	uint useRamp;
} present;

void main()
{
	vec3 value = texture(source, uv).rgb;
	if (present.useRamp != 0u)
	{
		const vec3 coordinate = (clamp(value, 0.0, 1.0) * 255.0 + 0.5) / 256.0;
		value = vec3(texture(ramp, vec2(coordinate.r, 0.5)).r, texture(ramp, vec2(coordinate.g, 0.5)).g,
			texture(ramp, vec2(coordinate.b, 0.5)).b);
	}
	color = vec4(value, 1.0);
}
