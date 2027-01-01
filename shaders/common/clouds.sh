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

// Value and change towards the light in one cell. Work out all four
// corners together. The two permutations of lattice(x,y) reduce to
// 34 * (x*x + (x+y)*(x+y)) + x+y modulo 289 since 34*34 is a multiple
// of 289. Even the far corner (289,289) is below 2^24.
vec2 cloudCell(vec2 p, vec2 light)
{
	vec2 i = mod(floor(p), 289.0);
	float s = i.x + i.y;
	float a = 34.0 * (i.x * i.x + s * s) + s;
	float up = 68.0 * s + 35.0;
	float right = up + 68.0 * i.x + 34.0;
	vec4 h = mod(vec4(a, a + right, a + up, a + right + up + 68.0), 289.0) / 289.0;
	vec2 f = fract(p);
	vec2 u = f * f * (3.0 - 2.0 * f);
	vec2 rows = mix(h.xz, h.yw, u.x);
	vec2 slope = vec2(mix(h.y - h.x, h.w - h.z, u.y), rows.y - rows.x);
	return vec2(mix(rows.x, rows.y, u.y), 6.0 * dot(light, slope * f * (1.0 - f)));
}

vec2 cloudTurn(vec2 p)
{
	return vec2(2.0 * p.x - p.y, p.x + 2.0 * p.y);
}

// First two terms of fbm. Turn the light with each octave. Its horizontal
// length tends to zero as the light passes overhead.
vec2 cloudBody(vec2 p, vec2 light)
{
	return 0.5 * cloudCell(p, light) + 0.25 * cloudCell(cloudTurn(p), cloudTurn(light));
}

// Low pass for the rough reflection. Keep the same base as the sky.
vec2 cloudRelief(vec2 p, vec3 sun, vec3 moon)
{
	vec2 light = mix(moon.xy, sun.xy, smoothstep(-0.11, 0.02, sun.z));
	vec2 body = cloudBody(p, light);
	return vec2(body.x, 0.18 - 0.48 * body.x - 0.72 * body.y);
}

#define CLOUD_SLICES 5
// The field has to stand this much above the threshold to reach the crest.
#define CLOUD_RISE 0.27

// A bank of clouds along the sight line, from its flat base to its domed
// crests. x: how much of the sky it hides, y: how much of the light reaches
// what is seen of it, z: how high that lies, 0 at the base and 1 at the crest.
// The slices share the field that casts the shadow on the ground. Each takes
// its three broad octaves where the ray meets it, so the flanks of a cloud
// stand over its base. The finer curls are worked out once.
vec3 cloudBank(vec2 at, vec3 ray, vec2 light)
{
	vec2 cell = at * u_skyPlane.y + u_skyPlane.zw;
	vec2 p = cell + vec2(0.0, u_clouds.w * 0.002);
	// Limit the slant distance at low elevation, so that the crests stay
	// attached to their bases.
	vec2 climb = ray.xy * (mix(0.34, 0.24, u_clouds.y) * inversesqrt(ray.z * ray.z + 0.16));
	vec2 q = cloudTurn(cloudTurn(cloudTurn(p + 0.4 * climb)));
	vec2 r = cloudTurn(q);
	float finer = noise(r);
	float fine = 0.0625 * noise(q) + 0.03125 * finer;
	float detail = fbm(cell * 3.0 - vec2(u_clouds.w * 0.004, 0.0), 2);
	// Round heads with sharp folds between them. Towards the horizon they
	// would be smaller than a pixel, the smallest first.
	float curls = 0.075 * (abs(2.0 * finer - 1.0) - 0.33) * smoothstep(0.06, 0.30, ray.z);
	curls += 0.055 * (abs(2.0 * noise(cloudTurn(r)) - 1.0) - 0.33) * smoothstep(0.17, 0.58, ray.z);

	vec2 turned = cloudTurn(cloudTurn(light));
	float edge = cloudThreshold() - 0.03;
	float soft = mix(0.07, 0.17, u_clouds.y);
	float left = 1.0;
	float bright = 0.0;
	float high = 0.0;
	for (int i = 0; i < CLOUD_SLICES; ++i)
	{
		float h = (float(i) + 0.25) / float(CLOUD_SLICES);
		vec2 s = p + climb * h;
		vec2 body = cloudBody(s, light);
		vec2 lobe = cloudCell(cloudTurn(cloudTurn(s)), turned);
		float excess = 0.75 * ((body.x + 0.125 * lobe.x + fine) / 0.96875) + 0.25 * detail - edge;
		excess += curls * (0.45 + 0.8 * h);
		float dense = smoothstep(0.0, soft, excess - CLOUD_RISE * h * h);
		// How much cloud stands over this point on the way to the light, from
		// the local slope. Filter it more than the outline: tiny ripples
		// break up the edge but cast no bands across the whole cloud.
		float towards = max(excess + 0.46 * (body.y + 0.052 * lobe.y), 0.0);
		float above = max(sqrt(towards / CLOUD_RISE) - h, 0.0);
		float through = exp(-1.9 * dense);
		float part = left * (1.0 - through);
		bright += part * exp(-2.1 * above);
		high += part * h;
		left *= through;
	}
	float hidden = 1.0 - left;
	return vec3(hidden, vec2(bright, high) / max(hidden, 0.0001));
}
