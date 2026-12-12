#version 450
layout(set = 0, binding = 1, std140) uniform ParticleMaterial
{
	vec4 state;
} material;
layout(set = 0, binding = 2) uniform sampler2D image;
layout(location = 0) in vec2 uv;
layout(location = 1) in vec4 diffuse;
layout(location = 0) out vec4 colour;

void main()
{
	colour = material.state.y != 0.0 ? texture(image, uv) * diffuse : diffuse;
	if (material.state.x >= 0.0 && floor(clamp(colour.a, 0.0, 1.0) * 255.0 + 0.5) < material.state.x)
		discard;
}
