// The clouds of our own sky (05-rendering.md), for the sky that draws them
// (shaders/sky) and the world they shade (shaders/world): on an endless
// plane u_skyPlane.x above the camera, worked out from noise.

uniform vec4 u_skyPlane; // x: the clouds' height above the camera, y: noise cells a map unit, zw: their drift in cells
uniform vec4 u_clouds;   // x: cover 0..1, y: size 0 small .. 1 large, z: seconds (the sky's) or how wet the ground is (the world's), w: the clouds' own seconds

// Follow the tangent to H/z at z = 0.30 near the horizon. A finite
// weather deck recedes below the line of sight. Match both the distance
// and its slope at the join so the drifting clouds do not bunch up or
// turn back. All views and light shafts sample the same weather field.
float cloudRange(float elevation, float classicFloor, bool modern)
{
	if (!modern)
	{
		return u_skyPlane.x / max(elevation, classicFloor);
	}
	float z = max(elevation, 0.0);
	float distanceToLayer = u_skyPlane.x / max(z, 0.30);
	return distanceToLayer * (1.0 + max(0.30 - z, 0.0) * (1.0 / 0.30));
}

// The clouds' noise lies on a lattice of whole numbers kept below 289 and
// mixed by a polynomial modulo 289, all of it exact in floats: a lattice
// point has one value whichever cell asks for it, so no cell's side shows as
// an edge, and the noise repeats every 289 cells.
float permute(float x)
{
	return mod((x * 34.0 + 1.0) * x, 289.0);
}

float lattice(vec2 i)
{
	vec2 at = mod(i, 289.0);
	return permute(permute(at.x) + at.y) / 289.0;
}

float noise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = p - i;
	vec2 u = f * f * (3.0 - 2.0 * f);
	float a = lattice(i);
	float b = lattice(i + vec2(1.0, 0.0));
	float c = lattice(i + vec2(0.0, 1.0));
	float d = lattice(i + vec2(1.0, 1.0));
	return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

// Each octave turned and grown by a matrix of whole numbers, so that the sum
// repeats every 289 cells as each octave does.
float fbm(vec2 p, int octaves)
{
	float sum = 0.0;
	float amplitude = 0.5;
	for (int i = 0; i < octaves; ++i)
	{
		sum += amplitude * noise(p);
		p = vec2(p.x * 2.0 - p.y, p.x + p.y * 2.0);
		amplitude *= 0.5;
	}
	return sum / (1.0 - 2.0 * amplitude);
}

float fbm(vec2 p)
{
	return fbm(p, 5);
}

// Keep the field before the cover threshold for relief inside solid clouds.
float cloudField(vec2 at, int detailOctaves)
{
	vec2 p = at * u_skyPlane.y + u_skyPlane.zw;
	// The clouds change their shape slowly as they drift.
	float d = fbm(p + vec2(0.0, u_clouds.w * 0.002));
	return 0.75 * d + 0.25 * fbm(p * 3.0 - vec2(u_clouds.w * 0.004, 0.0), detailOctaves);
}

float cloudThreshold()
{
	return mix(0.78, 0.08, u_clouds.x);
}

// How thick the clouds are at a point of their plane (map units).
float cloudDensity(vec2 at)
{
	float d = cloudField(at, 5);
	float threshold = cloudThreshold();
	return smoothstep(threshold, threshold + mix(0.12, 0.3, u_clouds.y), d);
}
