// Our own sky (05-rendering.md), for the sky that draws it (shaders/sky)
// and the water that mirrors it (shaders/world): the air coloured by the
// sun's height, the sun, the moon in its phase, the stars and the clouds
// (clouds.sh, included before).

uniform vec4 u_sun;         // xyz: towards the sun, w: modern graphics
uniform vec4 u_moon;        // xyz: towards the moon, w: the share of its face lit
uniform vec4 u_moonLight;   // xyz: whence the sun lights the moon
uniform vec4 u_stars[3];    // xyz: where east, north and up lie among the stars
uniform vec4 u_atmosphere;  // rain, snow, airborne dust, mist
uniform vec4 u_skyEvents;   // lightning intensity, strike azimuth, aurora, rainbow

// Match assets::lunarEclipse. Sample each ray on the lunar disc, and
// the centre of the disc for the cool light scattered through the sky.
float lunarShadow(vec3 ray, vec3 sun)
{
	return 1.0 - smoothstep(0.024, 0.044, length(ray + sun));
}

float visibleMoonlight()
{
	float shadow = lunarShadow(u_moon.xyz, u_sun.xyz) * smoothstep(-0.056, 0.044, u_moon.z);
	return u_moon.w * smoothstep(-0.05, 0.05, u_moon.z) * (1.0 - shadow);
}

float hash3(vec3 p)
{
	p = fract(p * 0.3183099 + vec3(0.1, 0.2, 0.3));
	p *= 17.0;
	return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}

vec3 sunColour(float height)
{
	return mix(vec3(1.0, 0.42, 0.18), vec3(1.0, 0.96, 0.9), smoothstep(0.0, 0.35, height));
}

// A long path through the air washes out the blue of the sky. Aerosols
// scatter more light towards the sun. This broad component also colours
// the haze on distant terrain, so the narrow aureole is added separately.
vec3 scatteredAir(vec3 ray, vec3 sun, float moonlight, float day)
{
	float h = max(ray.z, 0.0);
	float low = exp(-4.4 * h);
	float off = max(1.0 - dot(ray, sun), 0.0);
	float forward = 1.0 / (1.0 + 5.0 * off);
	float cloud = smoothstep(0.42, 1.0, u_clouds.x);
	vec3 night = mix(vec3(0.008, 0.014, 0.039), vec3(0.056, 0.076, 0.115), low);
	night += vec3(0.021, 0.043, 0.082) * moonlight;
	vec3 blue = mix(vec3(0.092, 0.291, 0.520), vec3(0.744, 0.812, 0.844), low);
	blue += vec3(0.164, 0.121, 0.067) * forward;
	blue = mix(blue, vec3(0.405, 0.469, 0.547) + 0.171 * low, cloud);
	vec3 colour = mix(night, blue, day);

	// The last light reaches the high air after the sun has set. A cool
	// shadow rises opposite the sun while the sunward horizon stays warm.
	float dusk = smoothstep(-0.20, -0.025, sun.z) * (1.0 - smoothstep(0.02, 0.32, sun.z));
	float sunward = 0.5 + 0.5 * dot(ray.xy, sun.xy);
	vec3 afterglow = mix(vec3(0.289, 0.271, 0.37), vec3(0.947, 0.455, 0.22), sunward * sunward);
	afterglow += vec3(0.068, 0.126, 0.093) * forward;
	float belt = 4.0 * low * (1.0 - low);
	colour += vec3(0.21, 0.09, 0.118) * belt * dusk;
	colour = mix(colour, afterglow, dusk * low * (1.0 - 0.72 * cloud));
	// Airborne sand is warm in direct light. Snow scatters light from
	// all around, even when the sun itself is below the horizon.
	colour = mix(colour, vec3(0.878, 0.675, 0.429), u_atmosphere.z * day * low * 0.68);
	vec3 snow = mix(vec3(0.087, 0.121, 0.178), vec3(0.759, 0.812, 0.87), day);
	return mix(colour, snow, u_atmosphere.y * (0.18 + 0.55 * low));
}

// The air seen along `ray` (no clouds, no sun disc).
vec3 air(vec3 ray, vec3 sun, float moonlight)
{
	float day = smoothstep(-0.12, 0.2, sun.z);
	if (u_sun.w > 0.5)
	{
		return scatteredAir(ray, sun, moonlight, day);
	}
	float low = pow(1.0 - max(ray.z, 0.0), 3.0);
	vec3 zenith = mix(vec3(0.008, 0.012, 0.035), vec3(0.18, 0.38, 0.78), day);
	vec3 horizon = mix(vec3(0.025, 0.035, 0.07), vec3(0.62, 0.76, 0.92), day);
	vec3 colour = mix(zenith, horizon, low);
	// The sunset: red towards the sun, low in the sky.
	float dusk = (1.0 - smoothstep(0.0, 0.3, sun.z)) * smoothstep(-0.2, 0.0, sun.z);
	float towards = 0.5 + 0.5 * dot(normalize(ray.xy + vec2(0.0001, 0.0)), normalize(sun.xy + vec2(0.0001, 0.0)));
	colour = mix(colour, vec3(0.95, 0.45, 0.22), dusk * low * towards * towards);
	// The moon lights the night sky a little.
	colour += vec3(0.02, 0.03, 0.06) * moonlight * (1.0 - day);
	// The glow round the sun, by the distance from it: exp(-k (1 - cos))
	// rather than a high power of the cosine, whose log near 1 some GPUs
	// take coarsely and drew rings.
	float off = 1.0 - clamp(dot(ray, sun), -1.0, 1.0);
	colour += sunColour(sun.z) * (exp(-48.0 * off) * 0.5 + exp(-6.0 * off) * 0.12) * smoothstep(-0.1, 0.05, sun.z);
	return colour;
}

// All three silhouettes (land, sea and sky) converge on the same light
// at the edge of the map, including the warm side of a sunset.
vec3 horizonFog(vec2 horizontal, vec3 fallback)
{
	if (u_sun.w <= 0.5)
	{
		return fallback;
	}
	vec3 ray = vec3(horizontal / max(length(horizontal), 0.001), 0.0);
	float moonlight = visibleMoonlight();
	vec3 horizon = scatteredAir(ray, u_sun.xyz, moonlight, smoothstep(-0.12, 0.2, u_sun.z));
	return mix(horizon, fallback, 0.26);
}

float skyMistShare(float share)
{
	// The slant path to the horizon crosses more low mist than a ray
	// overhead. A deep fog layer also obscures the reflected zenith.
	float deep = smoothstep(0.12, 0.78, u_atmosphere.w);
	return u_sun.w > 0.5 ? share * mix(0.42, 1.0, deep) : (share > 0.0 ? 1.0 : 0.0);
}

// The light behind the clouds. Use the distance between the directions
// for the small disc, so its rim stays smooth near the centre of the halo.
vec3 skyLights(vec3 colour, vec3 ray, vec3 sun, vec3 moon, float moonlight, float day, float behindMoon, float eclipse)
{
	float r = length(ray - sun);
	float disc = 1.0 - smoothstep(0.012, 0.015, r);
	float sunUp = smoothstep(-0.056, 0.044, sun.z);
	float halo = 0.15 / (1.0 + 56.0 * r * r) + 0.22 / (1.0 + 820.0 * r * r);
	vec3 light = mix(vec3(1.0, 0.58, 0.25), vec3(1.0, 0.946, 0.812), smoothstep(-0.02, 0.27, sun.z));
	colour += light * (halo * sunUp);
	// Only the part of the solar disc outside the moon remains visible.
	colour *= 1.0 - smoothstep(0.0, 0.19, eclipse) * behindMoon * 0.95;
	colour = mix(colour, light * 1.72, disc * smoothstep(-0.018, 0.014, sun.z) * (1.0 - behindMoon));
	float moonGlow = 1.0 / (1.0 + 65.0 * max(0.0, 1.0 - dot(ray, moon)));
	colour += vec3(0.119, 0.152, 0.21) * (moonGlow * moonlight * (1.0 - day));
	// The 22-degree ice halo is strongest through a thin veil.
	float veil = smoothstep(0.14, 0.46, u_clouds.x) * (1.0 - smoothstep(0.52, 0.74, u_clouds.x));
	vec3 source = day > 0.5 ? sun : moon;
	float strength = abs(2.0 * day - 1.0) * mix(moonlight, sunUp, day);
	vec3 ring = (vec3(0.931, 0.926, 0.921) - dot(ray, source)) * 123.0;
	return colour + exp(-ring * ring) * (0.049 * strength * veil);
}

// A faint band and a broken dust lane in the frame of the stars.
vec3 starBand(vec3 among, float visibility)
{
	float latitude = dot(among, vec3(0.364, -0.813, 0.454));
	float band = 1.0 - smoothstep(0.0, 0.284, abs(latitude));
	if (visibility * band < 0.001)
	{
		return vec3_splat(0.0);
	}
	vec2 p = vec2(among.x + 0.44 * among.z, among.z - 0.74 * among.y);
	float dust = noise(p * 12.0);
	float lane = abs(latitude + (dust - 0.5) * 0.086);
	float haze = (0.52 + 0.48 * noise(p * 42.0)) * smoothstep(0.0, 0.066, lane);
	return vec3(0.069, 0.061, 0.076) * (band * visibility * haze);
}

// A short trail crosses a different part of the sky in each interval.
// The interval divides the cloud clock's period and both ends are dark.
vec3 meteor(vec3 ray, float pixel)
{
	float span = floor(u_clouds.w / 85.0);
	float seed = hash3(vec3(span, 3.5, 2.2));
	float age = (mod(u_clouds.w, 85.0) - 11.0 - 60.0 * seed) * 1.45;
	if (age <= 0.0 || age >= 1.0)
	{
		return vec3_splat(0.0);
	}
	float angle = 6.283185 * hash3(vec3(span, 5.1, 7.3));
	vec2 bearing = vec2(cos(angle), sin(angle));
	vec3 head = normalize(vec3(bearing, 0.45 + 0.72 * seed));
	vec3 tangent = normalize(vec3(-bearing.y, bearing.x, -0.74));
	vec3 across = normalize(cross(head, tangent));
	float behind = 0.48 * age - dot(ray, cross(across, head));
	float width = clamp(pixel * 0.58, 0.0005, 0.0022);
	float offset = dot(ray, across) / width;
	float trail = exp(-offset * offset - 24.0 * abs(behind));
	float fade = smoothstep(0.0, 0.12, age) * (1.0 - smoothstep(0.48, 1.0, age));
	return vec3(0.77, 0.879, 1.0) * (trail * fade * max(0.0, dot(ray, head)) * smoothstep(-width, 0.0, behind));
}

// Northern curtains fold on the slow wind. Noise advances by a whole
// number of its periods during kCloudShapeSpan, including after a rest.
vec3 northernLights(vec3 ray, bool reflected)
{
	float share = u_skyEvents.z * smoothstep(0.05, 0.67, ray.y);
	if (share < 0.001)
	{
		return vec3_splat(0.0);
	}
	float time = u_clouds.w * 0.002;
	float x = ray.x / (0.55 + ray.y) + 0.145 * ray.z;
	float fold = noise(vec2(5.0 * x, 9.0 * time));
	float turn = mod(u_clouds.w, 85.0) * 0.07391983;
	float edge = 0.129 + 0.195 * fold + 0.024 * sin(28.0 * x + 2.0 * turn + 4.0 * fold);
	float h = ray.z - edge;
	if (reflected)
	{
		// The ripples spread a strip of the curtain over many directions.
		float rim = h - 0.052;
		return vec3(0.062, 0.232, 0.19) * (share / (1.0 + 47.0 * rim * rim));
	}
	float threads = noise(vec2(123.0 * x + 4.0 * fold, 21.0 * time));
	float sheet = smoothstep(-0.042, 0.016, h) * exp(-max(h, 0.0) * 7.7);
	float inner = ray.z - 0.39 + 0.064 * sin(9.0 * x + turn) + 0.046 * fold;
	sheet += 0.31 * smoothstep(-0.072, 0.0, inner) * exp(-max(inner, 0.0) * 9.0);
	float rays = 0.42 + 0.58 * threads;
	vec3 tint = mix(vec3(0.047, 0.49, 0.324), vec3(0.333, 0.087, 0.4), smoothstep(0.04, 0.31, h));
	return tint * (share * sheet * rays);
}

// Cirrus sits above the weather layer. Bend the projection towards
// the horizon and shear the coordinates with whole coefficients so the
// wind can wrap by 289 cells without the streaks jumping.
vec3 cirrus(vec3 colour, vec3 ray, vec2 origin, vec3 sun, float day)
{
	float visible = smoothstep(0.035, 0.23, ray.z) * (1.0 - u_clouds.x) * day;
	if (visible > 0.001)
	{
		vec2 p = origin * 0.000037 + ray.xy * (1.32 * inversesqrt(ray.z * ray.z + 0.072)) + u_skyPlane.zw;
		// The fibres shear even in still air. Advance their shape on the
		// same game clock as the weather layer, once around the lattice.
		float phase = u_clouds.w * 0.002;
		vec2 streak = vec2(p.x + p.y + phase, 3.0 * p.y - p.x);
		float field = fbm(streak + 0.24 * noise(p * 2.0 - vec2(0.0, phase)), 4);
		float veil = smoothstep(0.43, 0.79, field);
		vec3 tint = mix(vec3(0.943, 0.495, 0.322), vec3(0.925, 0.931, 0.948), smoothstep(0.01, 0.32, sun.z));
		colour = mix(colour, tint, veil * visible * 0.34);
	}
	return colour;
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

// First two terms of fbm, shared by the sky and its rough reflection.
// Turn the light with each octave. Keep its horizontal length so that
// the two sides meet smoothly in brightness as the light passes overhead.
vec2 cloudRelief(vec2 p, vec3 sun, vec3 moon)
{
	vec2 light = mix(moon.xy, sun.xy, smoothstep(-0.11, 0.02, sun.z));
	vec2 body = 0.5 * cloudCell(p, light) + 0.25 * cloudCell(cloudTurn(p), cloudTurn(light));
	// Thick centres receive less light from above. The side on which
	// the density falls towards the light is brighter.
	return vec2(body.x, 0.18 - 0.48 * body.x - 0.72 * body.y);
}

// The base is the same field that casts shadows on the ground. Probe
// the broader shapes higher on the ray for the crowns.
vec3 weatherClouds(vec3 colour, vec3 ray, vec2 at, vec3 sun, vec3 moon, float moonlight)
{
	float cover = u_clouds.x;
	float visibility = smoothstep(0.062, 0.32, ray.z) * smoothstep(0.0, 0.14, cover);
	if (visibility <= 0.0)
	{
		return colour;
	}
	// Keep all five octaves of the body. The smaller detail field starts
	// at triple frequency, so two octaves already resolve its edges.
	vec2 cell = at * u_skyPlane.y + u_skyPlane.zw;
	vec2 p = cell + vec2(0.0, u_clouds.w * 0.002);
	vec2 relief = cloudRelief(p, sun, moon);
	vec2 q = cloudTurn(cloudTurn(p));
	float body = relief.x + 0.125 * noise(q);
	q = cloudTurn(q);
	body += 0.0625 * noise(q);
	body += 0.03125 * noise(cloudTurn(q));
	float field = 0.75 * (body / 0.96875) + 0.25 * fbm(cell * 3.0 - vec2(u_clouds.w * 0.004, 0.0), 2);
	float edge = cloudThreshold();
	float base = smoothstep(edge - 0.062, edge + mix(0.085, 0.22, u_clouds.y), field);
	float crown = 0.0;
	if (cover > 0.105)
	{
		float top = fbm(p + ray.xy * 0.38, 2);
		crown = smoothstep(edge - 0.02, edge + 0.17, mix(top, field, 0.42)) * smoothstep(0.105, 0.19, cover);
	}
	float density = base + (1.0 - base) * crown * 0.84;
	if (density > 0.001)
	{
		float depth = smoothstep(0.30, 0.80, field);
		// Keep unit contrast in the midtones. Roll off both ends so the
		// sunlit rims retain their gradients where crown and slope add up.
		float lit = 0.65 + relief.y + 0.16 * (crown - base);
		lit = smoothstep(-0.25, 1.25, lit + 0.24 * (1.0 - base) - 0.22 * depth);
		float rain = smoothstep(0.57, 1.0, cover);
		float warm = smoothstep(-0.02, 0.31, sun.z);
		vec3 shade = mix(vec3(0.262, 0.201, 0.292), vec3(0.391, 0.48, 0.593), warm);
		vec3 white = mix(vec3(1.0, 0.547, 0.29), vec3(1.01, 0.984, 0.932), warm);
		float glare = 1.0 / (1.0 + 20.0 * max(1.0 - dot(ray, sun), 0.0));
		vec3 bright = mix(shade, white, lit);
		bright += white * (glare * (1.0 - density) * 0.43);
		bright *= 1.0 - rain * 0.415 - 0.13 * u_atmosphere.x;
		bright = mix(bright, vec3(0.725, 0.781, 0.839), u_atmosphere.y * 0.53);
		vec3 dark = vec3(0.021, 0.035, 0.07) + vec3(0.094, 0.129, 0.187) * (moonlight * lit);
		vec3 cloud = mix(dark, bright, smoothstep(-0.115, 0.152, sun.z));
		colour = mix(colour, cloud, density * visibility);
	}
	return colour;
}

// Dispersion in rain. The primary arc is red on the outside (42 degrees
// from the antisolar point). The fainter second arc reverses the order.
vec3 rainbows(vec3 colour, vec3 ray, vec3 sun)
{
	float share = u_skyEvents.w * smoothstep(0.0, 0.08, ray.z);
	if (share > 0.001)
	{
		float facing = -dot(ray, sun);
		vec3 primary = (facing - vec3(0.739, 0.749, 0.759)) * 97.0;
		vec3 secondary = (facing - vec3(0.629, 0.614, 0.599)) * 61.0;
		vec3 arc = exp(-primary * primary) + 0.29 * exp(-secondary * secondary);
		float inside = smoothstep(0.74, 0.774, facing);
		float shadow = smoothstep(0.63, 0.664, facing) * (1.0 - inside);
		colour += share * (0.183 * arc + 0.028 * inside - 0.071 * colour * shadow);
	}
	return colour;
}

// A flash keeps its shape throughout its decay. Its bearing seeds a
// broken channel and two forks, fixed in the world and in reflections.
float boltOffset(float height, float seed)
{
	float result = 0.0;
	float width = 0.093;
	float p = height * 11.0;
	for (int i = 0; i < 4; ++i)
	{
		float j = floor(p);
		float a = permute(mod(seed + j, 289.0));
		float b = permute(mod(seed + j + 1.0, 289.0));
		result += width * (mix(a, b, fract(p)) / 289.0 - 0.5);
		width *= 0.43;
		p = p * 3.15 + 11.0;
	}
	return result;
}

vec3 lightning(vec3 colour, vec3 ray)
{
	float flash = u_skyEvents.x;
	if (flash > 0.001)
	{
		float angle = u_skyEvents.y;
		vec2 direction = vec2(cos(angle), sin(angle));
		float h = ray.z;
		float x = dot(ray.xy, vec2(-direction.y, direction.x));
		float face = dot(ray.xy, direction);
		float spread = x * x + (h - 0.335) * (h - 0.335);
		float flare = max(face, 0.0) / (1.0 + 19.0 * spread);
		colour += vec3(0.41, 0.51, 0.73) * (flash * (0.122 + 0.83 * flare));
		if (face > 0.8 && abs(x) < 0.25 && h < 0.43)
		{
			float seed = floor(angle * 163.0);
			float path = x - boltOffset(h, seed);
			float forks = min(abs(path + 0.64 * max(0.28 - h, 0.0)), abs(path - 0.55 * max(0.195 - h, 0.0)));
			float branch = 1.0 - smoothstep(0.0, 0.0016, forks);
			float core = 1.0 - smoothstep(0.00041, 0.0026, abs(path));
			float halo = 0.28 / (1.0 + path * path * 13800.0);
			float bolt = core + halo + branch * 0.32 * smoothstep(0.077, 0.21, h);
			colour += vec3(1.06, 1.13, 1.35) * (flash * bolt * (1.0 - smoothstep(0.24, 0.43, h)));
		}
	}
	return colour;
}

// The sky seen along `ray` from above `origin` (map units): what lies
// behind the world, and what the water mirrors.
vec3 skyColour(vec3 ray, vec2 origin, bool modern)
{
	vec3 sun = normalize(u_sun.xyz);
	vec3 moon = normalize(u_moon.xyz);
	float moonUp = smoothstep(-0.05, 0.05, moon.z);
	float moonlight = modern ? visibleMoonlight() : u_moon.w * moonUp;
	vec3 colour = air(ray, sun, moonlight);
	vec3 background = colour;
	float day = smoothstep(-0.12, 0.2, sun.z);

	// The stars, fixed to the sky's directions: in some cells of a grid
	// round the eye a point at a place of its own, a pixel or so across
	// whatever the screen, of a brightness of its own.
	// The size of a pixel is taken outside the branch: derivatives inside
	// it are undefined and drew the stars as hollow shapes. The point keeps
	// clear of its cell's sides, so that no side cuts it.
	// They turn with the sky round its pole (rules::toStars).
	vec3 starlight = vec3_splat(0.0);
	const float cells = 140.0;
	vec3 among = ray.x * u_stars[0].xyz + ray.y * u_stars[1].xyz + ray.z * u_stars[2].xyz;
	float pixel = max(length(fwidth(among)), 1.0e-5);
	vec3 cell = floor(among * cells);
	float star = hash3(cell);
	bool starsVisible = !modern || (sun.z < -0.01 && u_clouds.x < 0.97);
	if (starsVisible && star > (modern ? 0.976 : 0.992))
	{
		vec3 inside = vec3(hash3(cell + 1.3), hash3(cell + 2.7), hash3(cell + 4.1));
		vec3 place = normalize(cell + 0.35 + 0.3 * inside);
		// On the sphere the point may fall near a side or out of the cell.
		vec3 within = place * cells - cell;
		float clear = step(0.25, min(within.x, min(within.y, within.z))) *
		              step(max(within.x, max(within.y, within.z)), 0.75);
		float away = length(among - place) / pixel;
		float shine = exp(-away * away * 0.45);
		float magnitude = pow(hash3(cell + 7.7), 3.0);
		float twinkle = 0.75 + 0.25 * sin(u_clouds.z * 3.0 + star * 5000.0);
		if (modern)
		{
			twinkle = 0.91 + 0.09 * sin(u_clouds.w * 1.256637 + star * 5000.0);
		}
		starlight = vec3(0.85, 0.9, 1.0) * clear * shine * (1.0 + 2.5 * magnitude) * twinkle * (1.0 - day) *
		            smoothstep(0.0, 0.15, ray.z);
		if (modern)
		{
			starlight *= (0.129 + 0.212 * magnitude) * shine;
			// At low resolution the point spread can reach into the next
			// cell. Fade the unsampled tail before the cell changes hands.
			vec3 edge = vec3_splat(0.5) - abs(among * cells - cell - vec3_splat(0.5));
			float margin = min(edge.x, min(edge.y, edge.z));
			starlight *= smoothstep(0.0, min(0.31, pixel * cells), margin);
		}
	}
	// The moon: a lit sphere, its phase growing smoothly with the days, its
	// dark seas and bright highlands, its dark side faintly seen at night.
	// Its rim smoothed over about a pixel (the size taken outside the branch,
	// as the stars').
	float moonRadius = modern ? mix(0.031, 0.024, smoothstep(0.0, 0.52, moon.z)) : 0.03;
	vec3 right = normalize(cross(moon, vec3(0.0, 0.0, 1.0)) + vec3(0.0001, 0.0, 0.0));
	vec3 up = cross(right, moon);
	vec2 q = vec2(dot(ray, right), dot(ray, up)) / moonRadius;
	float r = length(q);
	float rim = max(fwidth(r), 1.0e-4);
	float behindMoon = 0.0;
	float moonFace = 0.0;
	if (dot(ray, moon) > 0.0 && r < 1.0)
	{
		vec3 normal = q.x * right + q.y * up - sqrt(max(1.0 - r * r, 0.0)) * moon;
		float towards = dot(normal, normalize(u_moonLight.xyz));
		if (modern)
		{
			// The phase fixes the illuminated area. Both crescents face
			// the sun, including when the moon is waning.
			float phase = 1.0 - 2.0 * u_moon.w;
			vec3 side = sun - moon * dot(moon, sun);
			side *= inversesqrt(max(dot(side, side), 1.0e-8));
			towards = dot(normal, moon * phase + side * sqrt(max(0.0, 1.0 - phase * phase)));
		}
		// Round, not a flat cut disc: the light falls off towards the line
		// of the shadow, which its mountains and craters make ragged, and
		// its rim is a little darker than its middle.
		float rough = towards + 0.12 * (fbm(q * 5.0 + vec2(17.0, 2.0)) - 0.5);
		float lit = smoothstep(-0.03, 0.08, rough) * mix(0.25, 1.0, pow(clamp(rough, 0.0, 1.0), 0.6));
		lit *= mix(0.75, 1.0, sqrt(max(1.0 - r * r, 0.0)));
		float seas = smoothstep(0.42, 0.62, fbm(q * 1.4 + vec2(3.0, 7.0)));
		float albedo = mix(1.0, 0.58, seas) * (0.9 + 0.1 * fbm(q * 7.0 + vec2(11.0, 5.0)));
		float edge = 1.0 - smoothstep(1.0 - 1.5 * rim, 1.0, r);
		vec3 white = vec3(0.96, 0.95, 0.9) * albedo;
		// At night it shines on the dark; by day its lit part stands over the
		// blue as a pale disc, its dark part lost in the air.
		vec3 night = colour + white * (lit + 0.03);
		if (modern)
		{
			float shadow = lunarShadow(ray, sun);
			night = mix(night, colour + white * vec3(0.53, 0.152, 0.057) * lit, shadow);
			moonFace = edge * moonUp * smoothstep(0.0, 0.42, lit) * (1.0 - 0.8 * shadow);
		}
		vec3 byDay = mix(colour, mix(colour, white, modern ? 0.41 : 0.85), lit);
		colour = mix(colour, mix(night, byDay, day), edge * moonUp);
		behindMoon = edge * moonUp;
	}
	// Only distant stars are behind the moon. The aurora and meteors are
	// in the upper atmosphere, washed out over the lit crescent.
	if (modern && starsVisible)
	{
		float dark = 1.0 - smoothstep(-0.17, -0.01, sun.z);
		float visibility = dark * (1.0 - 0.7 * dark * moonlight);
		starlight *= visibility;
		starlight += starBand(among, visibility * smoothstep(0.02, 0.23, ray.z));
		float glare = moonlight / (1.0 + 124.0 * max(0.0, 1.0 - dot(ray, moon)));
		vec3 curtain = northernLights(ray, false) * (1.0 - 0.8 * glare);
		colour += (curtain + meteor(ray, pixel)) * (dark * (1.0 - moonFace));
	}
	colour += starlight * (1.0 - behindMoon);

	// The clouds on their plane, fading into the air far away.
	vec2 at = origin + ray.xy * cloudRange(ray.z, 0.02, modern);
	if (modern)
	{
		// The moon darkens the high sky as it covers the sun. The horizon
		// stays brighter under light scattered from outside the shadow.
		float eclipse = 1.0 - smoothstep(moonRadius - 0.0135, moonRadius + 0.0135, length(moon - sun));
		eclipse *= smoothstep(-0.056, 0.044, sun.z);
		colour = skyLights(colour, ray, sun, moon, moonlight, day, behindMoon, eclipse);
		colour = mix(colour, background, smoothstep(0.74, 0.97, u_clouds.x));
		colour = cirrus(colour, ray, origin, sun, day);
		colour = weatherClouds(colour, ray, at, sun, moon, moonlight);
		colour *= 1.0 - 0.68 * eclipse * smoothstep(0.0, 0.24, ray.z);
		colour = rainbows(colour, ray, sun);
		return lightning(colour, ray);
	}
	// The sun's disc.
	float disc = smoothstep(0.99965, 0.9998, dot(ray, sun));
	colour = mix(colour, sunColour(sun.z) * 6.0, disc * smoothstep(-0.03, 0.02, sun.z));
	float far = smoothstep(0.02, 0.18, ray.z);
	float density = cloudDensity(at) * far;
	if (density > 0.001)
	{
		// Lit from the side of the light: thinner towards it.
		vec3 light = sun.z > -0.05 ? sun : moon;
		vec2 towardsLight = normalize(light.xy + vec2(0.0001, 0.0)) * 1500.0;
		float shade = cloudDensity(at + towardsLight);
		float lit = 1.0 - 0.55 * shade;
		vec3 dayColour = sunColour(sun.z) * mix(0.55, 1.0, lit) * mix(1.0, 0.62, u_clouds.x * u_clouds.x);
		vec3 nightColour = vec3(0.05, 0.06, 0.09) * (0.3 + moonlight * lit);
		vec3 cloud = mix(nightColour, dayColour, day);
		// The silver lining towards the sun.
		cloud += sunColour(sun.z) * exp(-12.0 * (1.0 - clamp(dot(ray, sun), -1.0, 1.0))) * (1.0 - density) * 0.6 * day;
		// The light of the sky under them.
		cloud += air(vec3(0.0, 0.0, 1.0), sun, moonlight) * 0.25;
		colour = mix(colour, cloud, density);
	}
	// Far away, where the clouds fade, an overcast sky is grey to the horizon.
	float grey = smoothstep(0.7, 1.0, u_clouds.x);
	vec3 overcast = mix(vec3(0.03, 0.035, 0.05), vec3(0.55, 0.57, 0.6) * sunColour(sun.z), day);
	colour = mix(colour, overcast, grey * (1.0 - far));
	return colour;
}
