// An exterior window. The lead and timber stay at the surface. The glass
// mirrors the sky over the street. Behind it lies a small room, worked out
// along the ray from the eye: walls, boards, a dresser and curtains, and at
// night a lamp. It needs no geometry. What the lamp sends out into the street
// comes from assets::windowLights, which repeats the formula of `lamp` below.
// Included after clouds.sh and sky.sh.

// What a pane sees along `ray`, in linear light: the sky, and below it the
// other side of the street.
vec3 paneReflection(vec3 world, vec3 ray, float day)
{
	vec3 above = normalize(vec3(ray.xy, max(ray.z, 0.0) + 0.03));
	vec3 sky = air(above, u_sun.xyz, visibleMoonlight());
	float cloud = cloudDensity(world.xy + ray.xy * cloudRange(ray.z, 0.05, true));
	sky = mix(sky, 0.84 * day * vec3(0.99, 1.0, 1.03) + 0.04, 0.55 * cloud);
	vec3 street = vec3(0.060, 0.050, 0.040) * day + 0.002;
	return mix(street, sky * sky, smoothstep(-0.20, 0.16, ray.z));
}

// The room along `into` from a point `at` of the pane, both in map units: x
// along the wall, y up from the middle of the opening, z into the house.
// `lamp` is the strength of its light. `curtains` is 0 for a bare opening.
// `resolved` falls to 0 at a distance.
vec3 roomBehind(vec2 at, vec3 into, float phase, float day, float lamp, float curtains, float resolved)
{
	vec3 room = vec3(104.0, 88.0, 176.0);
	vec2 side = vec2(into.x < 0.0 ? -1.0 : 1.0, into.y < 0.0 ? -1.0 : 1.0);
	vec2 reach = (side * room.xy - at) / (side * max(abs(into.xy), vec2_splat(0.001)));
	float back = room.z / max(into.z, 0.05);
	vec3 hit = vec3(at, 0.0) + into * min(back, min(reach.x, reach.y));

	// Limewashed walls between oak posts over a dark wainscot, boards below,
	// beams above.
	vec3 paint = vec3(0.50, 0.42, 0.32) * mix(0.42, 1.0, smoothstep(-52.0, -40.0, hit.y));
	float run = back < reach.x ? hit.x : hit.z;
	float post = 56.0 * abs(fract(run / 56.0 + 0.31 * phase) - 0.5);
	paint = mix(vec3(0.15, 0.09, 0.05), paint, 1.0 - 0.8 * resolved * (1.0 - smoothstep(3.5, 5.5, post)));
	if (reach.y < min(back, reach.x))
	{
		float beam = 44.0 * abs(fract(hit.z / 44.0) - 0.5);
		vec3 ceiling = vec3(0.24, 0.16, 0.10) * mix(1.0, 0.5 + 0.5 * smoothstep(5.0, 7.5, beam), resolved);
		paint = side.y < 0.0 ? vec3(0.20, 0.125, 0.07) : ceiling;
	}
	else if (back < reach.x)
	{
		vec2 dresser = abs(hit.xy - vec2(52.0 * sin(3.1 * phase), -38.0)) - vec2(29.0, 50.0);
		paint = mix(vec3(0.13, 0.075, 0.04), paint, smoothstep(-1.0, 2.0, max(dresser.x, dresser.y)));
	}

	vec3 flame = vec3(58.0 * cos(phase), 6.0 + 18.0 * sin(2.3 * phase), 92.0 + 34.0 * sin(1.7 * phase));
	vec3 gap = hit - flame;
	// One lamp, so the corners stay dark.
	float pool = 1.0 / (1.0 + dot(gap, gap) / 2600.0);
	vec3 towards = flame - vec3(at, 0.0);
	float along = dot(towards, into);
	float miss = max(0.0, dot(towards, towards) - along * along);
	float halo = 1.0 / (1.0 + miss / 40.0) + 0.16 / (1.0 + miss / 900.0);
	vec3 warmth = mix(vec3(1.0, 0.34, 0.085), vec3(1.0, 0.60, 0.25), pool);
	vec3 lit = lamp * (paint * warmth * (0.05 + 3.2 * pool) + vec3(1.5, 0.93, 0.39) * halo);
	lit += paint * (day * (0.018 + 0.14 * exp(-hit.z / 70.0)));

	// Curtains a hand behind the glass, here drawn back, there nearly shut.
	vec2 cloth = at + into.xy * (9.0 / max(into.z, 0.05));
	float drawn = sin(5.3 * phase) > 0.68 ? 11.0 : 33.0 + 12.0 * sin(1.9 * phase);
	float hung = curtains * smoothstep(drawn - 1.5, drawn + 1.5, abs(cloth.x));
	float fold = 0.74 + 0.26 * resolved * sin(0.62 * cloth.x + 0.9 * sin(0.045 * cloth.y + phase));
	vec3 dye = sin(7.7 * phase) < 0.0 ? vec3(0.42, 0.13, 0.07) : vec3(0.46, 0.40, 0.28);
	vec3 fabric = dye * fold * (lamp * (0.45 + pool) * vec3(1.25, 0.72, 0.34) + 0.15 * day);
	return mix(lit, fabric, hung);
}

// `overlight`: the three small lights over a door (doorBay in facade.cpp)
// instead of a whole window. They are too small to light the street.
vec3 windowLight(float pane, bool overlight, vec2 uv, vec3 world, vec3 normal, vec3 viewDir,
                 vec3 dx, vec3 dy, vec2 slopeX, vec2 slopeY, float footprint)
{
	float facing = max(dot(normal, viewDir), 0.0);
	if (abs(normal.z) > 0.08 || facing <= 0.0)
	{
		return vec3_splat(0.0);
	}

	// Recover the bay centre even on mirrored or repeated wall sections.
	// Use the derivatives taken before the alpha test in fs_world.sc.
	float det = slopeX.x * slopeY.y - slopeX.y * slopeY.x;
	float inverseDet = sign(det) / max(abs(det), 1e-10);
	vec3 across = (dx * slopeY.y - dy * slopeX.y) * inverseDet;
	vec3 down = (dy * slopeX.x - dx * slopeY.x) * inverseDet;
	vec2 bayOffset = fract(uv) - vec2(0.5, overlight ? 0.164 : 0.3675);
	// Every pixel of a window must agree on its room. Round off the noise of
	// the derivatives, with the steps between whole and half units.
	vec3 centre = floor((world - across * bayOffset.x - down * bayOffset.y) / 16.0 + 0.515625) * 16.0;
	float phase = dot(centre, vec3(0.017, 0.013, 0.016)) + dot(normal.xy, vec2(1.4, 2.7));
	float room = 0.5 + 0.5 * sin(phase + 1.7 * sin(phase * 0.73));
	float night = 1.0 - smoothstep(-0.11, 0.14, u_sun.z);

	float width = max(1.0, length(across));
	float height = max(1.0, length(down));
	vec3 right = across / width;
	vec3 rise = -down / height;
	vec2 at = vec2(bayOffset.x * width, -bayOffset.y * height);
	vec3 into = vec3(-dot(viewDir, right), -dot(viewDir, rise), facing);

	// Blown glass is never flat. Each part of the pane leans its own way
	// and bends the line between the sky and the roofs across the street.
	float resolved = 1.0 - smoothstep(0.5, 3.0, footprint);
	vec2 lean = vec2(sin(0.31 * at.x + 1.7 * sin(0.13 * at.y + phase)),
	                 sin(0.23 * at.y + 1.3 * sin(0.19 * at.x - phase)));
	vec3 n = normalize(normal + (right * lean.x + rise * lean.y) * (0.045 * resolved));
	float edge = 1.0 - clamp(dot(n, viewDir), 0.0, 1.0);
	float edge2 = edge * edge;
	// Both faces of the glass reflect. Slightly more than they would under
	// this sky, whose sun and brightest clouds are left out.
	float mirror = 0.05 + 0.95 * edge2 * edge2 * edge;
	mirror = min(1.0, 3.6 * mirror / (1.0 + mirror));

	float flutter = 1.0 + 0.022 * sin(6.2831853 * u_water.y + phase)
	                   + 0.011 * sin(10.995574 * u_water.y - phase);
	float lamp = night * smoothstep(0.09, 0.37, room) * flutter * (0.45 + 0.55 * room);
	// Over a door the eye looks in just below the beams, past no curtain.
	vec3 inside = roomBehind(overlight ? at + vec2(0.0, 52.0) : at, into, phase, 1.0 - night, lamp,
	                         overlight ? 0.0 : 1.0, resolved);
	vec3 outside = paneReflection(world, reflect(-viewDir, n), 1.0 - night);
	return pane * mix(inside, outside, mirror);
}
