#version 450
layout(std140, set = 0, binding = 1) uniform OverlayPixel
{
	vec4 strength;
} u;
layout(set = 0, binding = 2) uniform sampler2D reflectionImage;
layout(location = 0) in vec4 inTex;
layout(location = 0) out vec4 colour;
void main()
{
	vec2 uv = inTex.w != 0.0 ? inTex.xy / inTex.w : inTex.xy;
	vec4 t0 = texture(reflectionImage, uv);
	float third = uintBitsToFloat(0x3eaaaaabu);
	float invLum = 1.0 - dot(t0.xyz, vec3(third));
	float doubled = invLum + invLum;
	float boosted = doubled + doubled;
	colour = vec4(1.0 - vec3(boosted) * u.strength.xyz, u.strength.w);
}
