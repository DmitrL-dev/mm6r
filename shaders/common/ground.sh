// Let the courses drift over several cells. Tighten the turn along one
// axis as the other opens out, keeping both the stone and its normal on
// the same continuous UVs through each bend. A sett is some twenty units
// across, a little more than a boot is long.
vec2 pavingCourses(vec2 at)
{
	vec2 p = at * vec2(1.0, -1.0) / 512.0;
	vec3 bow = sin(vec3(dot(p, vec2(3.31, 4.72)), dot(p, vec2(2.55, -3.29)), dot(p, vec2(-0.57, 1.22))));
	vec2 course = vec2(1.625 * p.x + 0.555 * p.y, 1.47 * p.y - 0.50 * p.x)
	              + (vec2(0.055, 0.045) + vec2(0.023, -0.018) * bow.z) * bow.xy
	              + vec2(0.18, -0.15) * bow.z;
	return 1.72 * course;
}

vec3 pavingTint(vec3 granite, vec2 bed, float coarse, float fine, float value, float footprint)
{
	granite *= vec3(1.02, 1.0, 0.98) + vec3(0.061, 0.013, -0.041) * coarse;
	// The swatch has nine courses. Centre a soft band of colour on each,
	// offset along successive rows and continuing past the texture wrap.
	// As a pixel spans a sett, leave only the broader patches of patina.
	vec2 course = vec2(5.37 * bed.x + 1.83 * bed.y, 9.0 * bed.y - 0.5);
	float mineral = 2.0 * noise(course) - 1.0;
	float detail = 1.0 - smoothstep(2.5, 10.0, footprint);
	float face = smoothstep(0.24, 0.46, value);
	float warmth = 0.42 * coarse + detail * (mineral + 0.45 * fine);
	float moss = smoothstep(0.06, 0.71, -coarse + 0.42 * fine);
	// Ochre and blue-grey on the high faces, lichen in sheltered joints.
	// Both tint directions preserve the shader's (0.27, 0.61, 0.12) value.
	return granite + value * mix(vec3(-0.056, 0.048, -0.118) * moss,
	                             vec3(0.116, -0.024, -0.139) * warmth, face);
}

// On paved cells the unused sector darkness carries the eight missing
// neighbours (assets::markPavingEdges). A missing diagonal rounds the inside
// corner of a bend even when both of its adjoining edges are shared.
float pavingWear(float darkness, vec2 uv, float coarse, float fine, float value)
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
	// Ground detail is continuous in map space. Let grit reach another
	// two courses down recessed joints before it covers the stone faces.
	// Its rim wanders by half a cell and lies thick, or the square would
	// end in a soft band along the sides of its cells.
	float reach = clamp(0.15 + coarse * 0.16 + fine * 0.13, 0.05, 0.30);
	reach += 0.17 * (1.0 - smoothstep(0.22, 0.46, value));
	return 1.0 - smoothstep(0.30 * reach, reach, radius);
}
