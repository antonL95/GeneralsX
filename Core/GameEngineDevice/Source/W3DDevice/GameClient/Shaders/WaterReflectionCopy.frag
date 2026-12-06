#version 450
layout(set = 0, binding = 2) uniform sampler2D reflectionImage;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 colour;
void main()
{
	colour = texture(reflectionImage, uv);
}
