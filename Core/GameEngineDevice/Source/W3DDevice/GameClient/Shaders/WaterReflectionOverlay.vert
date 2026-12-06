#version 450
layout(std140, set = 0, binding = 0) uniform OverlayVertex
{
	mat4 view;
	mat4 projection;
	mat4 viewToTexture;
} u;
layout(location = 0) in vec3 inPos;
layout(location = 0) out vec4 outTex;
void main()
{
	vec4 viewPos = u.view * vec4(inPos, 1.0);
	gl_Position = u.projection * viewPos;
	vec4 tc = u.viewToTexture * viewPos;
	outTex = vec4(tc.x, tc.y, 0.0, tc.z);
}
