#version 450
layout(location = 0) in vec3 biasedClipPosition;
layout(location = 1) in vec2 vertexUV;
layout(location = 2) in vec4 vertexDiffuse;
layout(location = 0) out vec2 uv;
layout(location = 1) out vec4 diffuse;
void main()
{
	gl_Position = vec4(biasedClipPosition, 1.0);
	uv = vertexUV;
	diffuse = vertexDiffuse;
}
