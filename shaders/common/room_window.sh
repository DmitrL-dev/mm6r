#ifndef MM6R_ROOM_WINDOW_SH
#define MM6R_ROOM_WINDOW_SH

// Interior normals face into the room.
// outside: rain, snow, signed local wind X, solar elevation.
// climate: retained moisture, frost, lightning, tavern.
// A negative climate.w marks exterior glass. Its outward normal and the
// wind in (outside.z, climate.z) are both in world space.
vec3 roomWindow(vec3 colour, vec3 world, vec3 normal, vec2 uv, vec4 outside, vec4 climate, float seconds)
{
	bool exterior = climate.w < 0.0;
	bool rose = !exterior && abs(normal.y) > 0.95;
	vec2 p = uv - vec2_splat(0.5);
	// The 144 by 134 lights have a central mullion and a high transom.
	// The rose is a continuous disc across all its radial triangles.
	// Coach panes collect moisture along the four sides of the frame.
	float edge = 0.5 - max(abs(p.x), abs(p.y));
	float seal = min(abs(p.x) - 0.021, abs(uv.y - 0.336) - 0.022);
	if (!exterior)
		edge = rose ? 0.5 - length(p) : min(edge, seal);
	float daylight = smoothstep(-0.11, 0.23, outside.w);
	float sky = (0.18 + 0.82 * daylight) * (1.0 - 0.45 * uv.y);
	float glass = smoothstep(0.025, 0.24, dot(colour, vec3(0.25, 0.60, 0.15)));
	float wind = exterior ? -dot(normal.xy, vec2(outside.z, climate.z)) : normal.x * outside.z;
	wind = clamp(wind, -1.0, 1.0);
	float rain = outside.x * (rose ? 0.17 : 0.10 + 0.90 * smoothstep(-0.12, 0.65, wind));

	// A phase per opening, including the upper storey. Keep the condensation
	// and the ice fixed to the glass while the water runs down it.
	float bay = world.y - normal.x * p.x * 144.0;
	float phase = bay * 0.031;
	if (exterior)
		phase = dot(world.xy, vec2(0.009, 0.006));
	else if (!rose)
		phase += world.x * 0.009 + (world.z + p.y * 134.0) * 0.017;
	float ripple = sin(19.0 * uv.x + phase + 1.7 * cos(13.0 * uv.y - phase));
	float sill = smoothstep(0.38, 1.0, uv.y + 0.045 * ripple);
	float rim = 1.0 - smoothstep(0.008, 0.145, edge + 0.014 * ripple);
	float damp = clamp(climate.x + 0.42 * rain + 0.27 * outside.y, 0.0, 1.0);
	float mist = damp * (0.17 * rim + 0.08 * sill);
	if (!exterior)
		mist += climate.w * (0.09 + 0.22 * damp) * sill * (0.82 + 0.18 * ripple);

	// Broken, branching ridges in the cold margins. Story frost can persist
	// under a dry sky; snowfall only thickens it along the sill.
	float cold = clamp(climate.y + 0.20 * outside.y * sill, 0.0, 1.0);
	vec2 branches = vec2(uv.x * 15.0 + phase + ripple * 0.34, uv.y * 9.0);
	vec2 veins = abs(fract(branches.xx + vec2(branches.y, -branches.y)) - vec2_splat(0.5));
	float crystal = 1.0 - smoothstep(0.025, 0.19, min(veins.x, veins.y));
	float ice = cold * (1.0 - smoothstep(0.0, 0.07 + 0.13 * cold, edge + 0.032 * ripple));
	ice *= 0.27 + 0.32 * crystal;

	// A narrow wet trail clears the haze. Each stream has a different
	// release time and speed. Its lower lip catches the brighter sky.
	float lane = uv.x * 13.0 + phase + 0.07 * ripple;
	float seed = fract(floor(lane) * 0.618034 + phase * 0.27);
	float across = fract(lane) - (0.23 + 0.54 * seed);
	float behind = fract(seconds * (0.31 + 0.27 * seed) + seed * 7.0 - uv.y * 0.69 + 0.04) - 0.04;
	float stream = rain * (1.0 - cold) * smoothstep(0.0, 0.06, edge);
	stream *= (1.0 - smoothstep(0.018, 0.090, abs(across))) * smoothstep(-0.018, 0.0, behind);
	float trail = stream * (1.0 - smoothstep(0.0, 0.24, behind));
	float bead = stream * (1.0 - smoothstep(0.0, 0.023, behind));

	// Preserve the dark leads and transmit the colours of the rose itself.
	float veil = (mist * (1.0 - trail) * (1.0 - ice) + ice) * (rose ? 0.31 : 1.0);
	vec3 diffuse = vec3(0.67, 0.81, 0.92) * (0.29 + 0.55 * sky);
	vec3 light = mix(colour, diffuse, glass * veil);
	// The world pass lights exterior panes with the rest of the coach.
	float flash = exterior ? 0.0 : clamp(climate.z, 0.0, 1.0);
	light += colour * ((rose ? 0.29 : 0.14) * sky + 0.54 * flash);
	light += glass * vec3(0.55, 0.78, 1.0) * (rose ? 0.28 : 1.0)
	       * (0.044 * sky + 0.23 * flash + (0.11 + sky) * (0.23 * bead + 0.04 * trail));
	return light;
}

#endif
