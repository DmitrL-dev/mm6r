$input v_texcoord0

// Light standing in the air between the eye and what it sees, for the alpha
// of the quarter-size highlights (WorldPass). Near the eye the march looks
// into the depth maps of the sun or the moon, so a tree, a roof or a hill
// cuts shafts into the haze. Farther on only the clouds are wide enough to.

#include <bgfx_shader.sh>
#include "clouds.sh"

SAMPLER2D(s_worldDepth, 1);
SAMPLER2DSHADOW(s_shadow0, 2);
SAMPLER2DSHADOW(s_shadow1, 3);
SAMPLER2DSHADOW(s_shadow2, 4);
uniform vec4 u_lens;           // near, far, focal length in pixels, outdoors
uniform vec4 u_shaftView[4];   // xyz the eye, forward, right and up to the view's edges;
                               // w how much a map unit of air scatters, then 1 with clouds,
                               // half the width of a furnished room (0: outdoors) and its depth
uniform vec4 u_shaftLight;     // xyz towards the light, w how far its shadows have faded
uniform mat4 u_shaftSquares[3]; // from the world to the three finest depth maps

#define NEAR_REACH 5200.0
#define FAR_REACH 20000.0

bool withinSquare(vec3 at)
{
	vec2 inset = min(at.xy, 1.0 - at.xy);
	return min(inset.x, inset.y) > 0.01 && at.z < 1.0;
}

// 1 where the light reaches a point of the air.
float seenByLight(vec3 world)
{
	vec3 at = mul(u_shaftSquares[0], vec4(world, 1.0)).xyz;
	if (withinSquare(at))
	{
		return shadow2D(s_shadow0, at);
	}
	at = mul(u_shaftSquares[1], vec4(world, 1.0)).xyz;
	if (withinSquare(at))
	{
		return shadow2D(s_shadow1, at);
	}
	at = mul(u_shaftSquares[2], vec4(world, 1.0)).xyz;
	if (withinSquare(at))
	{
		return shadow2D(s_shadow2, at);
	}
	return 1.0;
}

// What the clouds let through to it, as cloudLight in fs_world.sc.
float throughClouds(vec3 world)
{
	if (u_shaftView[1].w < 0.5)
	{
		return 1.0;
	}
	vec3 towards = u_shaftLight.xyz;
	return 1.0 - 0.92 * cloudDensity(world.xy + towards.xy * cloudRange(towards.z, 0.05, true));
}

// How much the haze `s` along the ray and `rise` above the eye gives. It
// settles: most of it lies no higher than the crowns, a thin rest above them.
// Keep its full depth at the eye and below, on a hill too. The farther glow
// is left to the air of the world (fs_world.sc), or it would bleach the land.
float airAt(float s, float rise)
{
	float up = max(rise, 0.0);
	return exp(-s / 3600.0) * (0.72 * exp(-up / 380.0) + 0.28 * exp(-up / 1500.0));
}

// The beams of a room's side windows in its dust. One square holds the whole
// room, and its walls, its frames and its furniture cut them out. None in the
// recess behind the counter, where a face is read.
float roomBeams(vec3 eye, vec3 ray, float range, float jitter)
{
	float span = range / 20.0;
	float light = 0.0;
	for (int i = 0; i < 20; ++i)
	{
		float s = (float(i) + jitter) * span;
		vec3 at = eye + ray * s;
		vec3 seen = mul(u_shaftSquares[0], vec4(at, 1.0)).xyz;
		light += shadow2D(s_shadow0, seen) * step(at.y, u_shaftView[3].w) * smoothstep(0.0, 90.0, s);
	}
	// Dust is coarse and throws light all ways, a little more of it onward.
	float onward = max(dot(ray, u_shaftLight.xyz), 0.0);
	return light * span * (0.26 + 0.34 * onward * onward);
}

float openAir(vec3 eye, vec3 ray, float range, float jitter)
{
	// Droplets throw most of the light onward: a glow round the sun, little
	// across its way. The small even part keeps shafts seen from the side.
	const float g = 0.70;
	float cosine = dot(ray, u_shaftLight.xyz);
	float lobe = (1.0 - g) * (1.0 - g) / (1.0 + g * g - 2.0 * g * cosine);
	float phase = 0.97 * lobe * sqrt(lobe) + 0.03;

	float reach = min(range, NEAR_REACH);
	float light = 0.0;
	float open = 0.0; // the same air with nothing standing in the light
	for (int j = 0; j < 3; ++j)
	{
		float mid = (float(j) + 0.5) / 3.0;
		float through = throughClouds(eye + ray * (mid * mid * reach));
		for (int i = 0; i < 6; ++i)
		{
			// Shorter steps near the eye, where a trunk is wide on the view.
			float t = (float(j * 6 + i) + jitter) / 18.0;
			float s = t * t * reach;
			vec3 at = eye + ray * s;
			float seen = mix(seenByLight(at), 1.0, max(u_shaftLight.w, smoothstep(3800.0, NEAR_REACH, s)));
			float part = airAt(s, at.z - eye.z) * (t * reach / 9.0);
			light += seen * through * part;
			open += part;
		}
	}
	if (range > NEAR_REACH)
	{
		float span = (range - NEAR_REACH) / 5.0;
		for (int i = 0; i < 5; ++i)
		{
			float s = NEAR_REACH + (float(i) + jitter) * span;
			vec3 at = eye + ray * s;
			float part = airAt(s, at.z - eye.z) * span;
			light += throughClouds(at) * part;
			open += part;
		}
	}
	// Light scattered more than once fills the rays between the shafts as
	// well, and the eye sees them against each other. Deepen the gaps, and
	// leave air with nothing in its light as it is.
	float share = clamp(light / max(open, 0.001), 0.0, 1.0);
	return light * mix(share, 1.0, 0.15) * phase;
}

void main()
{
	vec2 p = v_texcoord0;
	float z = texture2DLod(s_worldDepth, p, 0.0).r;
	float depth = u_lens.x / max(1.0 - z * (1.0 - u_lens.x / u_lens.y), 0.00001);
	vec3 eye = u_shaftView[0].xyz;
	vec2 across = 2.0 * p - 1.0;
	vec3 ray = u_shaftView[1].xyz + u_shaftView[2].xyz * across.x + u_shaftView[3].xyz * across.y;
	float stretch = length(ray);
	ray /= stretch;
	float range = min(depth * stretch, FAR_REACH);
	// A fixed pattern over four by four pixels hides the steps. The finish
	// averages it away again.
	float jitter = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
	float light = 0.0;
	if (u_shaftView[2].w > 0.5)
	{
		light = roomBeams(eye, ray, min(range, 3400.0), jitter);
	}
	else
	{
		light = openAir(eye, ray, range, jitter);
	}
	gl_FragColor = vec4(0.0, 0.0, 0.0, 1.0 - exp(-light * u_shaftView[0].w));
}
