#version 450
layout(std140, set = 0, binding = 0) uniform Cursor { vec4 bounds; } cursor;
layout(location = 0) out vec2 uv;
void main()
{
	uv = vec2(float(gl_VertexIndex & 1), float(gl_VertexIndex >> 1));
	gl_Position = vec4(mix(cursor.bounds.xy, cursor.bounds.zw, uv), 0.0, 1.0);
}
