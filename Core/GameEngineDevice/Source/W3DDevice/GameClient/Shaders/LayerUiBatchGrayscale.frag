#version 450
layout(set = 0, binding = 2) uniform sampler2D image;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 colour;
void main()
{
	vec3 staged = clamp((vec3(1.0) + texture(image, uv).rgb) * (128.0 / 255.0), 0.0, 1.0);
	const vec3 factor = vec3(165.0, 202.0, 142.0) / 255.0;
	float grey = clamp(dot(2.0 * staged - 1.0, 2.0 * factor - 1.0), 0.0, 1.0);
	colour = vec4(grey);
}
