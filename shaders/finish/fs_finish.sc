$input v_texcoord0

#include <bgfx_shader.sh>

SAMPLER2D(s_worldColour, 0);
SAMPLER2D(s_worldDepth, 1);
SAMPLER2D(s_highlights, 2);
uniform vec4 u_lens; // near, far, focal length in pixels, outdoors
uniform vec4 u_airTint; // rgb: the light in the air where it is thickest, w: 1 with any (fs_shafts.sc)

vec3 sourceAt(vec2 uv)
{
	return texture2DLod(s_worldColour, uv, 0.0).rgb;
}

float luma(vec3 c)
{
	return dot(c, vec3(0.24, 0.66, 0.10));
}

float depthRatio(vec2 uv)
{
	float z = texture2DLod(s_worldDepth, uv, 0.0).r;
	return max(1.0 - z * (1.0 - u_lens.x / u_lens.y), 0.00001);
}

float depthAt(vec2 uv)
{
	return u_lens.x / depthRatio(uv);
}

// Estimate the direction of high contrast edges and integrate along them.
// A weak unsharp mask keeps lower contrast surface details legible.
vec3 smoothEdges(vec2 p, vec2 d, float z, vec3 centre)
{
	vec2 e = vec2(d.x, -d.y);
	vec3 a = sourceAt(p - d);
	vec3 b = sourceAt(p + e);
	vec3 c = sourceAt(p - e);
	vec3 f = sourceAt(p + d);
	vec4 y = vec4(luma(a), luma(b), luma(c), luma(f));
	float lo = min(min(y.x, y.y), min(y.z, y.w));
	float hi = max(max(y.x, y.y), max(y.z, y.w));
	vec2 gradient = vec2(y.y + y.w - y.x - y.z, y.z + y.w - y.x - y.y);
	float yCentre = luma(centre);
	float range = max(hi, yCentre) - min(lo, yCentre);
	float edge = smoothstep(0.055, 0.21, range);
	vec3 sharpened = centre + clamp(centre - (a + b + c + f) * 0.25, vec3_splat(-0.05), vec3_splat(0.05)) * 0.32;
	if (edge < 0.001)
	{
		return sharpened;
	}
	vec2 along = vec2(-gradient.y, gradient.x) * d / max(length(gradient), 0.001);
	vec3 inner = 0.5 * (sourceAt(p - 0.55 * along) + sourceAt(p + 0.55 * along));
	vec3 outer = 0.5 * (sourceAt(p - 1.55 * along) + sourceAt(p + 1.55 * along));
	vec3 filtered = 0.62 * inner + 0.38 * outer;
	float yFiltered = luma(filtered);
	if (yFiltered < lo || yFiltered > hi)
	{
		filtered = inner;
	}
	vec3 base = mix(sharpened, filtered, edge * 0.78);

	// On a stair both immediate axes can cross the edge. The four
	// diagonals still identify the normal of the longer run.
	float slope = max(abs(gradient.x), abs(gradient.y));
	if (range <= 0.08 || slope <= range)
	{
		return base;
	}
	bool acrossX = abs(gradient.x) > abs(gradient.y);
	vec2 normalStep = acrossX ? vec2(d.x, 0.0) : vec2(0.0, d.y);
	vec3 neg = sourceAt(p - normalStep);
	vec3 pos = sourceAt(p + normalStep);
	float yn = luma(neg);
	float yp = luma(pos);
	bool back = abs(yn - yCentre) > abs(yp - yCentre);
	float yOther = back ? yn : yp;
	float delta = yOther - yCentre;
	// Protect thin ridges, soft gradients and alternating detail.
	float contrast = min(abs(yn - yp), abs(delta));
	if (contrast <= 0.55 * range)
	{
		return base;
	}

	// Occlusion can darken the foreground after filtering. Admit a smaller
	// contrast only where the neighbouring pixel is on a separate surface.
	vec2 across = (back ? -1.0 : 1.0) * normalStep;
	float strong = smoothstep(0.16, 0.25, range);
	float strength = strong;
	if (range < 0.25)
	{
		float otherZ = depthAt(p + across);
		float split = smoothstep(0.12, 0.32, abs(otherZ - z) / max(otherZ, z));
		strength = mix(strong, smoothstep(0.08, 0.15, range), split);
		if (strength <= 0.0)
		{
			return base;
		}
	}

	// Probe halfway across the edge, just beyond the adjacent column.
	// Opposite departures cancel. A two-pixel run gives 2/3 of a step,
	// a longer one gives a full step at the corner and a taper beyond.
	vec2 mid = p + 0.5 * across;
	vec2 reach = (acrossX ? vec2(0.0, d.y) : vec2(d.x, 0.0)) * (4.0 / 3.0);
	float sum = luma(sourceAt(mid - reach)) + luma(sourceAt(mid + reach));
	float turn = 2.0 * (sum - yCentre - yOther) / delta;
	float coverage = (0.42 + 0.05 * (strength - strong)) * smoothstep(0.04, 1.0, turn);
	strength *= smoothstep(1.0, 1.42, slope / range);
	strength *= smoothstep(0.55, 0.85, contrast / range);
	// Keep the directional filter on fine lines when the new estimate
	// would undo some of its existing blend across the edge.
	float prior = (luma(base) - yCentre) / delta;
	strength *= smoothstep(0.0, 0.025, coverage - prior);
	return mix(base, mix(centre, back ? neg : pos, coverage), strength);
}

// Paired horizons cancel on planar slopes. Ignore distant occluders at
// silhouettes and cap the screen radius when close to a wall.
float horizon(vec2 p, vec2 stepUV, float radius, float centre)
{
	// Inverse depth is affine across a projected plane. Measure both
	// slopes at the centre depth so even a steep ramp cancels exactly.
	vec2 ratio = vec2(depthRatio(p + stepUV), depthRatio(p - stepUV));
	vec2 delta = (ratio * (centre / u_lens.x) - 1.0) * centre;
	vec2 slopes = delta * inversesqrt(delta * delta + vec2_splat(radius * radius));
	// Close to an indoor surface the pixel cap shrinks each sample's
	// reach in world space. Match its depth range to that shorter reach
	// so a distant wall cannot pick up copies of a foreground silhouette.
	float nearRoom = (1.0 - u_lens.w) * (1.0 - smoothstep(400.0, 1000.0, centre));
	vec2 fade = mix(vec2(42.0, 124.0), radius * vec2(0.55, 1.8), nearRoom);
	vec2 weight = 1.0 - smoothstep(vec2_splat(fade.x), vec2_splat(fade.y), abs(delta));
	return max(dot(slopes, weight) - 0.09, 0.0);
}

float occlusion(vec2 p, vec2 d, float z)
{
	if (z > 5500.0)
	{
		return 0.0;
	}
	float worldPerPixel = z / u_lens.z;
	float r = clamp(28.0 / worldPerPixel, 2.0, 27.0);
	vec2 nearUV = d * r * 0.32;
	vec2 farUV = d * r;
	float radius = worldPerPixel * r;
	float shade = horizon(p, vec2(nearUV.x, 0.0), radius * 0.32, z);
	shade += horizon(p, vec2(0.0, nearUV.y), radius * 0.32, z);
	shade += horizon(p, farUV * 0.707, radius, z);
	shade += horizon(p, vec2(farUV.x, -farUV.y) * 0.707, radius, z);
	shade += horizon(p, vec2(-0.42, 0.25) * farUV, radius * 0.49, z);
	shade += horizon(p, vec2(0.25, 0.42) * farUV, radius * 0.49, z);
	return min(0.39, shade * 0.098) * (1.0 - smoothstep(2500.0, 5500.0, z));
}

vec3 glow(vec2 p)
{
	vec2 d = 1.65 / vec2(textureSize(s_highlights, 0));
	vec2 e = vec2(d.x, -d.y);
	vec3 c = texture2DLod(s_highlights, p, 0.0).rgb * 4.0;
	c += texture2DLod(s_highlights, p - d, 0.0).rgb + texture2DLod(s_highlights, p + d, 0.0).rgb;
	c += texture2DLod(s_highlights, p - e, 0.0).rgb + texture2DLod(s_highlights, p + e, 0.0).rgb;
	c += texture2DLod(s_highlights, p + vec2(0.0, d.y), 0.0).rgb * 2.0;
	c += texture2DLod(s_highlights, p - vec2(0.0, d.y), 0.0).rgb * 2.0;
	c += texture2DLod(s_highlights, p + vec2(d.x, 0.0), 0.0).rgb * 2.0;
	c += texture2DLod(s_highlights, p - vec2(d.x, 0.0), 0.0).rgb * 2.0;
	return c * 0.0625;
}

// The light in the air from the alpha of the small picture. Nine texels
// take out the pattern of its march. Leave out those of another distance:
// a trunk before a bright field must not get a halo.
float airLight(vec2 p, float z)
{
	vec2 size = vec2(textureSize(s_highlights, 0));
	vec2 at = p * size;
	vec2 middle = floor(at) + 0.5;
	float sum = 0.0;
	float total = 0.0;
	for (int j = -1; j <= 1; ++j)
	{
		for (int i = -1; i <= 1; ++i)
		{
			vec2 texel = middle + vec2(float(i), float(j));
			vec2 uv = texel / size;
			vec2 tent = max(1.5 - abs(texel - at), vec2_splat(0.0));
			float other = depthAt(uv);
			float weight = tent.x * tent.y / (1.0 + 30.0 * abs(other - z) / max(min(other, z), 1.0)) + 0.00001;
			sum += weight * texture2DLod(s_highlights, uv, 0.0).a;
			total += weight;
		}
	}
	return sum / total;
}

void main()
{
	vec2 p = v_texcoord0;
	vec2 d = 1.0 / vec2(textureSize(s_worldColour, 0));
	float z = depthAt(p);
	vec4 centre = texture2DLod(s_worldColour, p, 0.0);
	vec3 c = max(smoothEdges(p, d, z, centre.rgb), vec3_splat(0.0));
	// The long diagonals of a terrain cell can occlude both horizons.
	// Ease those artificial creases without losing contact around boots
	// and masonry. Only opaque rock in the main world marks alpha above 1.
	float bank = clamp(centre.a - 1.0, 0.0, 1.0);
	c *= 1.0 - occlusion(p, d, z) * (1.0 - 0.84 * bank);
	if (u_airTint.w > 0.5)
	{
		// Most of it where the picture is dark. Around the sun the sky
		// already holds the same glow.
		c += u_airTint.rgb * (airLight(p, z) * (1.0 - 0.7 * clamp(luma(c), 0.0, 1.0)));
	}
	c += glow(p) * mix(0.38, 0.22, u_lens.w);
	// The existing palette and sky are display-referred. Preserve midtones
	// and gently roll off the extra range of sunlit surfaces and fire.
	float y = luma(c);
	c *= mix(vec3(0.96, 1.0, 1.07), vec3(1.045, 1.015, 0.965), smoothstep(0.12, 0.72, y));
	// Keep the colours of sunlit plaster and foliage in the same range
	// as the shaded wood. Ease into the black point on exterior shots.
	float outside = u_lens.w;
	c = mix(vec3_splat(luma(c)), c, 0.95 - 0.105 * outside);
	float shadow = 1.0 - smoothstep(0.0, 0.42, y);
	c += outside * shadow * (vec3(0.011, 0.018, 0.022) - c * 0.062);
	c = max(vec3_splat(0.0), c * 1.075 - 0.012);
	vec3 high = max(c - 0.72, vec3_splat(0.0));
	// Match the slope of the linear segment at the start of the shoulder.
	c = min(c, vec3_splat(0.72)) + 0.28 * high / (high + 0.28);
	vec2 corner = p - 0.5;
	c *= 1.0 - 0.10 * smoothstep(0.09, 0.48, dot(corner, corner));
	gl_FragColor = vec4(c, 1.0);
}
