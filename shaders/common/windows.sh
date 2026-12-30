// The lead and timber stay at the surface. Only the glass shows the
// reflected sky and the light source a short way behind the opening.
vec3 windowLight(float pane, vec2 uv, vec3 world, vec3 normal, vec3 viewDir,
                 vec3 dx, vec3 dy, vec2 slopeX, vec2 slopeY)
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
	vec2 bayOffset = fract(uv) - vec2(0.5, 0.3675);
	vec3 centre = world - across * bayOffset.x - down * bayOffset.y;
	float phase = dot(centre, vec3(0.017, 0.013, 0.016)) + dot(normal.xy, vec2(1.4, 2.7));
	float room = 0.5 + 0.5 * sin(phase + 1.7 * sin(phase * 0.73));
	float night = 1.0 - smoothstep(-0.11, 0.14, u_sun.z);

	// The reflection picks up the upper sky at grazing angles. A room
	// without a lamp still has a cool sheen under moonlight.
	float sky = smoothstep(-0.25, 0.60, reflect(-viewDir, normal).z);
	float edge = 1.0 - facing;
	vec3 reflected = mix(vec3(0.010, 0.018, 0.026), vec3(0.048, 0.078, 0.130), sky);
	reflected *= (0.23 + 0.77 * edge * edge) * (1.0 - 0.84 * night);

	vec2 sight = vec2(dot(viewDir, across) / max(1.0, length(across)),
	                  dot(viewDir, down) / max(1.0, length(down)));
	vec2 inside = bayOffset / vec2(0.405, 0.2525) - sight * (0.39 / max(0.36, facing));
	vec2 lamp = inside - vec2(0.44 * cos(phase), 0.32 + 0.19 * sin(phase));
	float pool = 1.0 / (1.0 + dot(lamp, lamp) * 3.8);
	float flutter = 1.0 + 0.022 * sin(6.2831853 * u_water.y + phase)
	                   + 0.011 * sin(10.995574 * u_water.y - phase);
	float occupied = smoothstep(0.09, 0.37, room);
	float intensity = night * occupied * flutter * (0.42 + 0.58 * room);
	intensity *= (0.16 + 0.96 * pool) * smoothstep(0.04, 0.55, facing);
	vec3 warmth = mix(vec3(1.0, 0.30, 0.068), vec3(1.0, 0.56, 0.20), pool);
	return pane * (reflected + intensity * warmth);
}
