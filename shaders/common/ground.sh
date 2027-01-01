// Wind the granite courses across the street, keeping the original sett
// density. Two shorter bends vary joint spacing, the long one moves both
// axes together. Stay in continuous world space for slopes and mip choice.
vec2 pavingCourses(vec2 at)
{
	vec2 p = at * vec2(1.0, -1.0) / 512.0;
	vec3 bow = sin(vec3(dot(p, vec2(3.31, 4.72)), dot(p, vec2(2.55, -3.29)), dot(p, vec2(-0.08, 2.60))));
	return vec2(1.625 * p.x + 0.555 * p.y, 1.47 * p.y - 0.50 * p.x)
	       + vec2(0.055, 0.045) * bow.xy + vec2(0.08, -0.06) * bow.z;
}

// On paved cells the unused sector darkness carries the eight missing
// neighbours (assets::markPavingEdges). A missing diagonal rounds the inside
// corner of a bend even when both of its adjoining edges are shared.
float pavingWear(float darkness, vec2 uv, float coarse, float grain, float value)
{
	float mask = floor(0.5 - darkness);
	if (mask <= 0.0)
	{
		return 0.0;
	}
	vec4 bits = mask * vec4(0.5, 0.25, 0.125, 0.0625);
	vec4 sides = step(vec4_splat(0.5), fract(bits));
	vec4 corners = step(vec4_splat(0.5), fract(bits / 16.0));
	vec4 d = vec4(uv, 1.0 - uv);
	d *= d;
	vec4 nearEdge = mix(vec4_splat(1.0), d, sides);
	vec4 nearCorner = mix(vec4_splat(1.0), d + d.yzwx, corners);
	vec4 nearest = min(nearEdge, nearCorner);
	float radius = sqrt(min(min(nearest.x, nearest.y), min(nearest.z, nearest.w)));
	// Ground detail is continuous in map space. Let dirt creep further
	// along the darker joints, leaving the stone faces readable.
	float wear = clamp(0.16 + coarse * 0.09 + grain * 0.13 + (0.42 - value) * 0.18, 0.07, 0.32);
	return 1.0 - smoothstep(0.008, wear, radius);
}
