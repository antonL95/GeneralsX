#version 450
layout(location = 0) in vec4 clipPosition;
layout(location = 1) in vec2 backdropUV;
layout(location = 2) in float opacity;
layout(location = 0) out vec2 uv;
layout(location = 1) out float alpha;
void main()
{
	gl_Position = clipPosition;
	uv = backdropUV;
	alpha = opacity;
}
