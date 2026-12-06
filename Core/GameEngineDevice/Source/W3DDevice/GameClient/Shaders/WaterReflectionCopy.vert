#version 450
layout(std140, set = 0, binding = 0) uniform Reflection
{
	vec4 clipBounds;
	vec4 inverseTargetSize;
} reflection;
layout(location = 0) out vec2 uv;
void main()
{
	vec2 corner = vec2(float(gl_VertexIndex & 1), float(gl_VertexIndex >> 1));
	vec2 clip = mix(reflection.clipBounds.xy, reflection.clipBounds.zw, corner);
	gl_Position = vec4(clip.x - reflection.inverseTargetSize.x, -clip.y + reflection.inverseTargetSize.y, 0.0, 1.0);
	uv = vec2(corner.x, 1.0 - corner.y);
}
