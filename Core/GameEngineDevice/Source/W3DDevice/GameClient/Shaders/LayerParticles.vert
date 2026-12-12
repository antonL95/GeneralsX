#version 450
layout(set = 0, binding = 0, std140) uniform ParticleView
{
	vec4 viewRows[3];
	vec4 projectionRows[4];
	vec4 cameraRight;
	vec4 cameraUp;
	vec4 boundsCenter;
	vec4 boundsExtent;
	vec4 geometry;
} view;

struct ParticleRecord
{
	vec4 positionSize;
	float angle;
	uint colour;
	float groundAlpha;
	uint motionSlot;
};

struct MotionState
{
	vec4 positionSize;
	vec4 velocityRate;
	vec4 factors;
	uvec4 identity;
};

layout(set = 0, binding = 36, std430) readonly buffer ParticleMotion
{
	MotionState motion[];
};

layout(set = 0, binding = 37, std430) readonly buffer ParticleRecords
{
	ParticleRecord records[];
};

layout(set = 0, binding = 18) uniform sampler2D terrain;
layout(set = 0, binding = 19) uniform sampler2D border;
layout(location = 0) out vec2 uv;
layout(location = 1) out vec4 diffuse;

const vec2 corners[4] = vec2[4](vec2(-0.5, 0.5), vec2(-0.5, -0.5), vec2(0.5, -0.5), vec2(0.5, 0.5));
const vec2 flatCorners[4] = vec2[4](vec2(1, 1), vec2(1, -1), vec2(-1, -1), vec2(-1, 1));
const vec2 texcoords[4] = vec2[4](vec2(0, 0), vec2(0, 1), vec2(1, 1), vec2(1, 0));
const int quadIndices[6] = int[6](0, 1, 2, 2, 3, 0);
const float twoPi = 6.28318530717958647692;
const int maxBandVertices = 8;
const int slotsPerBand = (maxBandVertices - 2) * 3;

struct ClipVertex
{
	vec3 position;
	vec2 texcoord;
	float clearance;
};

vec3 toView(vec3 position)
{
	vec4 p = vec4(position, 1);
	return vec3(dot(view.viewRows[0], p), dot(view.viewRows[1], p), dot(view.viewRows[2], p));
}

vec4 project(vec3 position)
{
	vec4 p = vec4(position, 1);
	return vec4(dot(view.projectionRows[0], p), dot(view.projectionRows[1], p),
		dot(view.projectionRows[2], p), dot(view.projectionRows[3], p));
}

vec2 turn(vec2 position, vec2 rotation)
{
	return vec2(position.x * rotation.x - position.y * rotation.y,
		position.x * rotation.y + position.y * rotation.x);
}

float legacyCell(float coordinate)
{
	float almostOne = uintBitsToFloat(0x3f7fffffu);
	return trunc((floatBitsToUint(coordinate) & 0x80000000u) != 0u ? coordinate - almostOne : coordinate);
}

float groundHeight(vec2 position)
{
	vec2 grid = position * view.geometry.w;
	vec2 baseCell = vec2(legacyCell(grid.x), legacyCell(grid.y));
	ivec2 cell = ivec2(baseCell + view.geometry.yy);
	ivec2 terrainSize = textureSize(terrain, 0);
	if (any(lessThan(cell, ivec2(1))) || any(greaterThan(cell, terrainSize - 3)))
	{
		ivec2 borderSize = textureSize(border, 0);
		return texelFetch(border, clamp(cell, ivec2(0), borderSize - 1), 0).r * view.geometry.z;
	}

	vec2 frac = grid - baseCell;
	float p0 = texelFetch(terrain, cell, 0).r;
	float p2 = texelFetch(terrain, cell + ivec2(1), 0).r;
	if (frac.y > frac.x)
	{
		float p3 = texelFetch(terrain, cell + ivec2(0, 1), 0).r;
		return (p3 + (1.0 - frac.y) * (p0 - p3) + frac.x * (p2 - p3)) * view.geometry.z;
	}
	float p1 = texelFetch(terrain, cell + ivec2(1, 0), 0).r;
	return (p1 + frac.y * (p2 - p1) + (1.0 - frac.x) * (p0 - p1)) * view.geometry.z;
}

ClipVertex intersection(ClipVertex a, ClipVertex b, float threshold)
{
	float distance = b.clearance - a.clearance;
	float t = abs(distance) < 1e-6 ? 0.5 : clamp((threshold - a.clearance) / distance, 0.0, 1.0);
	return ClipVertex(a.position + (b.position - a.position) * t, a.texcoord + (b.texcoord - a.texcoord) * t, threshold);
}

int clipBand(ClipVertex inputVertices[maxBandVertices], int count, float threshold, bool keepAbove,
	out ClipVertex outputVertices[maxBandVertices])
{
	ClipVertex previous = inputVertices[count - 1];
	bool previousInside = keepAbove ? previous.clearance >= threshold : previous.clearance <= threshold;
	int written = 0;
	for (int i = 0; i < count; ++i)
	{
		ClipVertex current = inputVertices[i];
		bool inside = keepAbove ? current.clearance >= threshold : current.clearance <= threshold;
		if (inside != previousInside)
			outputVertices[written++] = intersection(previous, current, threshold);
		if (inside)
			outputVertices[written++] = current;
		previous = current;
		previousInside = inside;
	}
	return written;
}

bool groundCorner(vec3 center, float size, vec2 rotation, out ClipVertex vertex, out float alphaScale)
{
	ClipVertex quad[maxBandVertices];
	float minHeight = 0.0;
	float maxHeight = 0.0;
	for (int i = 0; i < 4; ++i)
	{
		vec2 offset = turn(corners[i], rotation) * size;
		vec3 position = center + view.cameraRight.xyz * offset.x + view.cameraUp.xyz * offset.y;
		float clearance = position.z - (groundHeight(position.xy) + 0.25);
		quad[i] = ClipVertex(position, texcoords[i], clearance);
		minHeight = i == 0 ? clearance : min(minHeight, clearance);
		maxHeight = i == 0 ? clearance : max(maxHeight, clearance);
	}
	if (maxHeight <= 0.0)
		return false;

	float fadeHeight = clamp((maxHeight - minHeight) * 0.30, 1.0, 16.0);
	bool fadeBand = gl_VertexIndex < slotsPerBand;
	int slot = gl_VertexIndex % slotsPerBand;
	int triangle = slot / 3;
	int corner = slot % 3;
	int index = corner == 0 ? 0 : triangle + corner;
	ClipVertex band[maxBandVertices];
	int count;
	if (minHeight >= fadeHeight)
	{
		if (fadeBand || triangle >= 2)
			return false;
		vertex = quad[index];
		alphaScale = 1.0;
		return true;
	}
	if (fadeBand)
	{
		ClipVertex above[maxBandVertices];
		int aboveCount = clipBand(quad, 4, 0.0, true, above);
		if (aboveCount < 3)
			return false;
		count = aboveCount;
		if (maxHeight > fadeHeight)
			count = clipBand(above, aboveCount, fadeHeight, false, band);
		else
			band = above;
	}
	else
	{
		if (maxHeight <= fadeHeight)
			return false;
		count = clipBand(quad, 4, fadeHeight, true, band);
	}
	if (triangle + 2 >= count)
		return false;
	vertex = band[index];
	alphaScale = fadeBand ? clamp(vertex.clearance * (1.0 / fadeHeight), 0.0, 1.0) : 1.0;
	return true;
}

void main()
{
	ParticleRecord particle = records[gl_InstanceIndex];
	vec3 center = particle.positionSize.xyz;
	if (particle.motionSlot != 0u)
		center = motion[particle.motionSlot - 1u].positionSize.xyz;
	float size = particle.positionSize.w;
	gl_Position = vec4(2, 2, 2, 1);
	uv = vec2(0);
	diffuse = vec4(0);
	if (any(greaterThan(abs(center - view.boundsCenter.xyz), view.boundsExtent.xyz + size)))
		return;

	diffuse = unpackUnorm4x8(particle.colour).zyxw;
	int shape = int(view.geometry.x);
	bool isFlat = shape == 1;
	float angle = particle.angle * (twoPi / 256.0);
	if (isFlat)
		angle = -(particle.angle / 255.0) * twoPi;
	vec2 rotation = vec2(cos(angle), sin(angle));
	if (shape == 2)
	{
		ClipVertex vertex;
		float alphaScale;
		if (size <= 0.0 || particle.groundAlpha <= 0.0 || !groundCorner(center, size, rotation, vertex, alphaScale))
			return;
		uv = vertex.texcoord;
		diffuse.a = floor(clamp(particle.groundAlpha * alphaScale, 0.0, 1.0) * 255.0) / 255.0;
		gl_Position = project(toView(vertex.position));
		return;
	}

	int corner = quadIndices[gl_VertexIndex];
	uv = texcoords[corner];
	vec2 offset = turn(isFlat ? flatCorners[corner] : corners[corner], rotation) * size;
	vec3 position = isFlat ? toView(center + vec3(offset, 0)) : toView(center) + vec3(offset, 0);
	gl_Position = project(position);
}
