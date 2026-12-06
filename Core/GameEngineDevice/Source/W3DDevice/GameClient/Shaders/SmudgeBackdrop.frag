#version 450
layout(set = 0, binding = 2) uniform sampler2D backdrop;
layout(location = 0) in vec2 uv;
layout(location = 1) in float alpha;
layout(location = 0) out vec4 colour;
void main()
{
	colour = vec4(texture(backdrop, uv).rgb, alpha);
}
