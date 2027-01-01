// Our own water (05-rendering.md), for the sea behind the world
// (shaders/sky) and the water of the map, its wells and fountains
// (shaders/world): its surface the waves of every length the CPU works out
// each frame (render/sea_waves.h), three bands of them, each a tile of
// their slopes and, at each level of its mips, of how much those vary
// within it, all in one atlas. The sky is mirrored by the mean slope a pixel sees (sky.sh,
// included before), more of it the lower the eye looks across; the sun by
// every ripple in it, as rough as they vary there: points where single
// ripples turn it into the eye near, a broad path far off, nothing drawn;
// the foam on the shore as hard as the wind.

SAMPLER2D(s_waves, 7);
uniform vec4 u_water;  // x: 1 for water (the world's), y: seconds, zw: whither the wind blows, as long as it is hard
uniform vec4 u_waves;  // xyz: 1 over each band's tile in map units (0: no waves), w: the slope variance finer than them
uniform vec4 u_waveTurns; // xyz: each band's tile turned from the wind, radians; w: a band's height in the atlas
uniform vec4 u_eye;    // xyz: the camera; w: (the sky's) the brightness of the sea and the fog
uniform vec4 u_waterColour; // rgb: the water's own colour, its texture's mean (its pattern is not drawn)
uniform vec4 u_splashes[8]; // xy: the middle of a fountain's falling water, z: how far round it it meets the pool
                            // (0: none, negative: four separate jets), w: the pool's height

// The atlas (render/sea_waves.h): a band's tile of 128 cells, 8 levels.
#define WAVE_CELLS 128.0
#define WAVE_LEVELS 8.0
#define WAVE_ATLAS_WIDTH 196.0

// Whither the wind blows over the water (a unit vector).
vec2 windWay()
{
	float hard = length(u_water.zw);
	return hard > 0.001 ? u_water.zw / hard : vec2(1.0, 0.0);
}

// The moments of band `band`'s slopes at level `level` (a whole number) at
// `cell` (level 0 cells of its tile, any number: the tile repeats), smoothed
// between the cells: x, y the mean, z, w the mean squares, in the tile's
// frame.
vec4 waveLevel(float band, float level, vec2 cell)
{
	float side = WAVE_CELLS / exp2(level);
	vec2 origin = level < 0.5 ? vec2(0.0, 0.0)
	                          : vec2(WAVE_CELLS + 2.0, WAVE_CELLS - 2.0 * side + 2.0 * (level - 1.0));
	origin.y += band * u_waveTurns.w;
	vec2 within = fract(cell / WAVE_CELLS) * side;
	vec2 at = (origin + 1.0 + within) / vec2(WAVE_ATLAS_WIDTH, 3.0 * u_waveTurns.w);
	return texture2DLod(s_waves, at, 0.0);
}

// The moments of band `band`'s slopes over a pixel at `cell` (as
// waveLevel) `size` level 0 cells across: between the two levels nearest
// that size; the last level alone where the pixel holds a whole tile.
vec4 waveBand(float band, vec2 cell, float size)
{
	float lod = clamp(log2(max(size, 0.0001)), 0.0, WAVE_LEVELS - 1.0);
	float low = floor(lod);
	if (low >= WAVE_LEVELS - 1.0)
	{
		return waveLevel(band, low, cell);
	}
	return mix(waveLevel(band, low, cell), waveLevel(band, low + 1.0, cell), lod - low);
}

// Band `band`'s waves over a pixel at `at` (in the wind's frame, map units)
// `size` map units across, its tile `scale` (1 over it) turned `turn` from the
// wind, its slopes `strength` times as steep: x, y the mean slope in the
// wind's frame; z, w how much they vary along the wind and across it.
vec4 waveBandSeen(float band, vec2 at, float size, float scale, float turn, float strength)
{
	float c = cos(turn);
	float s = sin(turn);
	vec2 inTile = vec2(c * at.x + s * at.y, -s * at.x + c * at.y) * (scale * WAVE_CELLS);
	vec4 m = waveBand(band, inTile, size * scale * WAVE_CELLS);
	vec2 mean = m.xy * strength;
	vec2 spread = max(m.zw - m.xy * m.xy, vec2_splat(0.0)) * (strength * strength);
	// Back to the wind's frame: the mean turned, the spread along its axes.
	return vec4(c * mean.x - s * mean.y, s * mean.x + c * mean.y, c * c * spread.x + s * s * spread.y,
	            s * s * spread.x + c * c * spread.y);
}

// The waves a pixel sees at `at` (map units), its sides `dx` and `dy` on the
// water, in a river flowing `down` (a unit vector) as much as `river` (0..1):
// xy the mean slope there in the world's frame, z and w how much the slopes
// vary within it along the wind and across it. The ripples are steeper where
// a gust blows harder (slow patches of the wind), as on a real sea. A
// river's current carries its ripples at some 70 units a second, two layers
// of them half a while apart, each let go and taken anew as the other is
// seen, so that none stretches; the long waves of the wind do not reach it.
vec4 seaWaves(vec2 at, vec2 dx, vec2 dy, vec2 down, float river)
{
	if (u_waves.x <= 0.0)
	{
		return vec4(0.0, 0.0, 0.0001, 0.0001);
	}
	vec2 wind = windWay();
	vec2 side = vec2(-wind.y, wind.x);
	// Turning the whole atlas with every gust moves a distant crest by
	// hundreds of metres. Keep its phase on the map and steer its slopes.
	bool modern = u_sun.w > 0.5;
	vec2 p = modern ? at : vec2(dot(at, wind), dot(at, side));
	// A pixel's size: between the mean of its sides and its longer side, so
	// that the water a slanting pixel holds is neither lost nor smeared.
	float shorter = min(length(dx), length(dy));
	float longer = max(length(dx), length(dy));
	float size = max(sqrt(shorter * longer), 0.25 * longer);
	vec2 drift = vec2(u_water.y * 0.02, u_water.y * -0.013);
	if (modern)
	{
		// Resolve short ripples through their slope variance. Across the
		// view a pixel is narrow, yet along it many crests share one: take
		// them together, or they break into speckles. The gusts traverse
		// one noise period during the same hour as the waves.
		size = max(3.0, max(size * 1.15, 0.82 * longer));
		drift = vec2(1.0, -1.0) * (u_water.y * (289.0 / 3600.0));
	}
	float gust = 0.55 + 0.9 * (0.65 * noise(at / 2600.0 + drift) + 0.35 * noise(at / 900.0 - drift * (modern ? 1.0 : 1.7)));
	vec4 waves = waveBandSeen(0.0, p, size, u_waves.x, u_waveTurns.x, 1.0) * (1.0 - river);
	waves.zw *= 1.0 - river;
	if (river > 0.01)
	{
		const float period = 2.0; // seconds
		const float speed = 70.0; // map units a second
		float first = fract(u_water.y / period);
		float second = fract(u_water.y / period + 0.5);
		vec2 flow = (modern ? down : vec2(dot(down, wind), dot(down, side))) * (speed * period);
		float share = 1.0 - abs(2.0 * first - 1.0);
		vec2 one = p - flow * first;
		vec2 other = p - flow * second;
		vec4 still = waveBandSeen(1.0, p, size, u_waves.y, u_waveTurns.y, gust) +
		             waveBandSeen(2.0, p, size, u_waves.z, u_waveTurns.z, gust);
		vec4 flowing = mix(waveBandSeen(1.0, other, size, u_waves.y, u_waveTurns.y, gust) +
		                       waveBandSeen(2.0, other, size, u_waves.z, u_waveTurns.z, gust),
		                   waveBandSeen(1.0, one, size, u_waves.y, u_waveTurns.y, gust) +
		                       waveBandSeen(2.0, one, size, u_waves.z, u_waveTurns.z, gust),
		                   share);
		waves += mix(still, flowing, river);
	}
	else
	{
		waves += waveBandSeen(1.0, p, size, u_waves.y, u_waveTurns.y, gust);
		waves += waveBandSeen(2.0, p, size, u_waves.z, u_waveTurns.z, gust);
	}
	waves.zw += vec2_splat(0.5 * u_waves.w * gust * gust);
	if (modern)
	{
		// Remove the atlas's preferred axis and restore the stronger
		// along-wind slope. Its unresolved variance stays in wind space.
		vec2 slope = waves.xy * vec2(0.89, 1.15);
		// Opposing winds can cancel. Fade to the average over all
		// bearings before windWay falls back to an arbitrary axis.
		float steer = smoothstep(0.001, 0.02, length(u_water.zw));
		vec2 directed = 0.84 * slope + 0.30 * wind * dot(slope, wind);
		waves.xy = mix(0.99 * slope, directed, steer);
		waves.zw = mix(vec2_splat(0.5 * (waves.z + waves.w)), waves.zw, steer);
		return waves;
	}
	return vec4(wind * waves.x + side * waves.y, waves.zw);
}

// The normal of the water whose waves are `waves` (seaWaves).
vec3 wavesNormal(vec4 waves)
{
	float resolved = u_sun.w > 0.5 ? inversesqrt(1.0 + 44.0 * (waves.z + waves.w)) : 1.0;
	return normalize(vec3(-waves.xy * resolved, 1.0));
}

// A rough water surface sees a broad cone of the sky. Keep the large
// shapes on the same cloud plane and use the sun's separate slope integral
// below for its disc. Tiny stars and cloud fibres average into the sky.
vec3 waterSky(vec3 ray, vec2 origin)
{
	if (u_sun.w <= 0.5)
	{
		return skyColour(ray, origin, false);
	}
	vec3 sun = u_sun.xyz;
	float day = smoothstep(-0.12, 0.2, sun.z);
	float moon = visibleMoonlight();
	vec3 sky = scatteredAir(ray, sun, moon, day);
	float cover = u_clouds.x;
	float clear = 1.0 - smoothstep(0.54, 0.97, cover);
	if (day > 0.0 && cover > 0.0)
	{
		vec2 at = origin + ray.xy * cloudRange(ray.z, 0.08, true);
		vec2 p = at * u_skyPlane.y + u_skyPlane.zw + vec2(0.0, u_clouds.w * 0.002);
		float edge = cloudThreshold();
		vec2 relief = cloudRelief(p, sun, u_moon.xyz);
		float cloud = smoothstep(edge - 0.12, edge + 0.23, relief.x / 0.75);
		float visible = smoothstep(0.08, 0.38, ray.z) * smoothstep(0.0, 0.14, cover);
		float lightness = mix(0.83, 0.44, cover * cover) - 0.07 * u_atmosphere.x;
		vec3 light = sunColour(sun.z) * (lightness * (1.0 + 0.42 * relief.y));
		sky = mix(sky, light, cloud * visible * day * 0.75);
	}
	if (day < 1.0)
	{
		float off = max(0.0, 1.0 - dot(ray, u_moon.xyz));
		vec3 lunar = vec3(0.32, 0.41, 0.56) * (moon / (1.0 + 121.0 * off));
		sky += (northernLights(ray, true) + lunar) * ((1.0 - day) * clear);
	}
	if (u_skyEvents.w > 0.001)
	{
		vec3 arc = (dot(ray, -sun) - vec3(0.739, 0.749, 0.759)) * 33.0;
		sky += exp(-arc * arc) * (0.072 * u_skyEvents.w);
	}
	float strike = dot(ray.xy, vec2(cos(u_skyEvents.y), sin(u_skyEvents.y)));
	sky += vec3(0.32, 0.42, 0.65) * (u_skyEvents.x / (1.0 + 8.0 * max(0.0, 1.0 - strike)));
	return sky;
}

// The water whose own colour lit is `base`, at `at`, seen from the eye
// `towardsEye` (a unit vector), its waves' `normal` there: the sky mirrored
// by them, the more the lower the eye looks across it (Fresnel). In a map's
// fog the sky is its colour (`haze` rgb), as much as it is thick (w, 0..1):
// the water mirrors the fog, not the sky behind it. Where the mirrored
// world shows (`near` rgb, as much as w), it, not the sky. `rough` is how much
// the slopes vary within the pixel, both ways together (seaWaves z + w).
vec3 waterSurface(vec3 base, vec3 at, vec3 towardsEye, vec3 normal, float rough, vec4 haze, vec4 near)
{
	bool modern = u_sun.w > 0.5;
	if (modern)
	{
		// Looking low over the water the eye meets the near flanks of the
		// ripples, and their far ones hide behind the crests. On the mean
		// the surface it sees leans its way: the more, the rougher the water
		// and the lower the eye. Such a sea mirrors the blue above, not the
		// white rim of the sky.
		float flatness = max(length(towardsEye.xy), 0.001);
		float climb = max(towardsEye.z, 0.0) / flatness;
		float lean = 0.75 * rough / max(climb, 0.8 * sqrt(rough) + 0.001);
		normal = normalize(normal + vec3(towardsEye.xy * (lean / flatness), 0.0));
	}
	vec3 mirrored = reflect(-towardsEye, normal);
	// A downward ray meets another wave. Use the horizon there rather
	// than folding a second image of bright clouds over the crest.
	mirrored.z = max(modern ? mirrored.z : abs(mirrored.z), 0.01);
	vec3 sky = mix(waterSky(normalize(mirrored), at.xy), haze.rgb, haze.w);
	float facing = clamp(dot(normal, towardsEye), 0.0, 1.0);
	if (modern)
	{
		// The half-resolution mirror is cleared to transparent black.
		// Filtering across a silhouette already weights its RGB by coverage.
		sky = near.rgb + sky * (1.0 - near.a);
		// At grazing angles a trough is masked by neighbouring crests.
		// Blend towards the mean normal before evaluating Fresnel.
		float below = clamp(towardsEye.z, 0.0, 1.0);
		facing = mix(below, facing, mix(0.26, 0.84, smoothstep(0.0, 0.55, below)));
		// Sun-facing wave slopes admit more light into the water. Keep
		// the response in the lit body colour, including the shallow banks.
		float flank = clamp(dot(normal.xy, u_sun.xy), -0.28, 0.28) *
		              smoothstep(0.0, 0.2, u_sun.z) * (1.0 - u_clouds.x);
		vec3 body = base * (0.75 + vec3(0.22, 0.57, 0.48) * flank);
		// Fresnel apportions light. The scene and the mirror both use
		// the world's display transfer (gamma 2).
		float grazing = 1.0 - facing;
		float g2 = grazing * grazing;
		float reflected = 0.02 + 0.98 * g2 * g2 * grazing;
		return sqrt(mix(body * body, sky * sky, reflected));
	}
	sky = mix(sky, near.rgb, near.a);
	float share = 0.02 + 0.98 * pow(1.0 - facing, 5.0);
	return mix(base * 0.75, sky, share);
}

// How hard the wind blows over the water: about 0.5 under a clear sky, up
// to 1.2 under a covered one.
float waterHard()
{
	return length(u_water.zw);
}

// How much foam the waves break into on the shore: little on a calm sea.
float foamShare()
{
	return mix(0.2, 1.0, smoothstep(0.6, 1.0, waterHard()));
}

// The sun mirrored by the ripples a pixel sees, from the eye `towardsEye`
// (a unit vector), its `waves` (seaWaves), `light` (0..1) of the sun
// reaching it (shadows, clouds, fog): as much as the share of the ripples
// there turned to mirror the sun into the eye (their slopes spread about the
// mean as a Gaussian, Beckmann's microfacets; Fresnel). Near, where a pixel
// holds a ripple or two, single points; far, a path under the sun towards
// the eye. None with the sun down. Added to the water's colour.
vec3 sunOnWater(vec3 towardsEye, vec4 waves, float light)
{
	vec3 sun = normalize(u_sun.xyz);
	float shown = light * smoothstep(0.0, 0.1, sun.z);
	vec3 halfway = normalize(sun + towardsEye);
	if (shown <= 0.001 || halfway.z <= 0.01)
	{
		return vec3_splat(0.0);
	}
	// The slope a ripple needs to turn the sun into the eye, off the mean.
	vec2 off = -halfway.xy / halfway.z - waves.xy;
	vec2 wind = windWay();
	vec2 along = vec2(dot(off, wind), dot(off, vec2(-wind.y, wind.x)));
	// The sun's disc is not a point.
	vec2 spread = waves.zw + vec2_splat(u_sun.w > 0.5 ? 0.0016 : 0.0001);
	float share = exp(-0.5 * (along.x * along.x / spread.x + along.y * along.y / spread.y)) /
	              (6.2831853 * sqrt(spread.x * spread.y));
	float fresnel = 0.02 + 0.98 * pow(1.0 - clamp(dot(halfway, towardsEye), 0.0, 1.0), 5.0);
	float h2 = halfway.z * halfway.z;
	float mirrored = min(fresnel * share / (4.0 * max(towardsEye.z, 0.05) * h2 * h2), 40.0);
	if (u_sun.w > 0.5)
	{
		// The glitter path remains broad, with room for wave detail in
		// its bright centre. Dust and a solar eclipse veil direct light.
		float radius = mix(0.031, 0.024, smoothstep(0.0, 0.52, u_moon.z));
		float visible = smoothstep(radius - 0.0135, radius + 0.0135, length(sun - u_moon.xyz));
		visible *= 1.0 - 0.58 * u_atmosphere.z;
		float highlight = (0.69 + 0.18 * sun.z) * mirrored / (0.68 + mirrored);
		return sunColour(sun.z) * (shown * visible * highlight);
	}
	const float brightness = 8.0; // the sun's light against the sky's
	return sunColour(sun.z) * brightness * shown * mirrored;
}

// Where a fountain's water falls into its pool (u_splashes) at `at`: rings
// of ripples running out from the line it falls along, both ways, fading as
// they go, and foam broken along that line. xy: the slope they add, z: the
// foam. Bend the crests with the resolved water slope. Suppress rings
// shorter than two pixels using the footprint from before the alpha test.
vec3 splashes(vec3 at, vec2 slope, float footprint)
{
	vec3 sum = vec3_splat(0.0);
	for (int i = 0; i < 8; ++i)
	{
		vec4 splash = u_splashes[i];
#ifdef MM6R_FRAME_DATA_SH
		// Only the Modern world pass sees carved fountains. Outside, the indoor
		// drop texels hold each jet's impact, radius and phase. No reads
		// over the sea or beyond the reach of the outgoing ripples.
		if (splash.z < 0.0 && abs(at.z - splash.w) < 8.0)
		{
			vec2 offset = at.xy - splash.xy;
			if (dot(offset, offset) < 4.84 * splash.z * splash.z)
			{
				for (int j = 0; j < 4; ++j)
				{
					vec4 jet = frameDrop(4 * i + j);
					float radius = max(jet.z, 0.001);
					vec2 p = (at.xy - jet.xy) / radius;
					float r = length(p);
					if (r < 36.0)
					{
						float fade = 1.0 - r / 36.0;
						vec2 radial = p / max(r, 1.0);
						float resolved = 1.0 - smoothstep(1.0, 3.2, footprint / radius);
						float bend = clamp(4.0 * dot(radial, slope), -1.0, 1.0);
						float crest = cos(0.94 * r - 12.56637 * fract(u_water.y) + jet.w + bend);
						float ripple = fade * fade * resolved;
						sum.xy += radial * (0.23 * ripple * crest);
						// The impact aerates the pool. Only short arcs of the
						// outward ripples carry bubbles away from the jet.
						float foam = 0.060 * ripple * smoothstep(0.42, 0.98, crest) * (0.5 + 0.5 * bend);
						if (r < 8.0)
						{
							vec2 drift = vec2(18.0, -22.0) * (u_water.y * (289.0 / 3600.0));
							float churn = mix(0.5, noise(p * 0.44 + drift + vec2_splat(jet.w)), resolved);
							foam += (0.35 + 0.54 * churn) * (1.0 - smoothstep(1.0, 4.0 + 4.0 * churn, r));
						}
						sum.z = max(sum.z, foam);
					}
				}
			}
		}
#endif
		if (splash.z > 0.0 && abs(at.z - splash.w) < 8.0)
		{
			vec2 off = at.xy - splash.xy;
			float d = length(off);
			float ring = d - splash.z;
			float away = abs(ring);
			if (away < 200.0)
			{
				const float k = 0.52;     // ripples some 12 units long
				const float speed = 23.0; // map units a second
				vec2 way = (d > 0.001 ? off / d : vec2(1.0, 0.0)) * (ring < 0.0 ? -1.0 : 1.0);
				float fade = exp(-away / 50.0);
				float phase = k * (away - speed * u_water.y);
				vec2 drift = vec2(u_water.y * 3.0, u_water.y * -2.0);
				float detail = 1.0;
				if (u_sun.w > 0.5)
				{
					// Sprite fountains use the same filtering. Fit full cycles
					// of both the ripple and the noise lattice into the hour.
					float turns = floor(k * speed * 3600.0 / 6.2831853 + 0.5);
					phase = k * away - 6.2831853 * fract(u_water.y * (turns / 3600.0));
					phase += clamp(4.0 * dot(way, slope), -1.0, 1.0);
					drift = vec2(37.0, -25.0) * (u_water.y * (289.0 / 3600.0));
					detail = 1.0 - smoothstep(2.0, 6.0, footprint);
					fade *= detail;
				}
				sum.xy += way * (0.25 * fade * cos(phase));
				float broken = 0.55 + 0.45 * noise(at.xy / 6.0 + drift);
				if (u_sun.w > 0.5)
				{
					broken = mix(0.775, broken, detail);
				}
				sum.z = max(sum.z, (1.0 - smoothstep(3.0, 18.0, away)) * broken);
			}
		}
	}
	return sum;
}

// A fountain's falling water drawn as water (water_sprites.h): the pixel
// painted `painted` in the original's picture, the sprite lit `lit`, at
// `at`: its surface faces the eye, bent by ripples running down it; it
// mirrors the sky the more the more it turns away (Fresnel), glints where it
// turns the sun into the eye, and between is water full of air, white where
// the picture is light, the water's own colour where it is dark.
vec3 fallingWater(vec3 painted, vec3 lit, vec3 at)
{
	vec3 towardsEye = normalize(u_eye.xyz - at);
	vec3 across = vec3(-towardsEye.y, towardsEye.x, 0.0);
	across = dot(across, across) > 0.000001 ? normalize(across) : vec3(1.0, 0.0, 0.0);
	vec2 p = vec2(dot(at.xy, across.xy) / 5.0, at.z / 9.0 + u_water.y * 4.0);
	float bendAcross = noise(p) - 0.5;
	float bendUp = noise(p * 1.7 + vec2(3.1, 7.7)) - 0.5;
	vec3 normal = normalize(towardsEye + across * (bendAcross * 1.6) + vec3(0.0, 0.0, bendUp * 0.8));
	vec3 mirrored = reflect(-towardsEye, normal);
	mirrored.z = abs(mirrored.z) + 0.02;
	vec3 sky = waterSky(normalize(mirrored), at.xy);
	float facing = clamp(dot(normal, towardsEye), 0.0, 1.0);
	float fresnel = 0.02 + 0.98 * pow(1.0 - facing, 5.0);
	float light = dot(painted, vec3(0.3, 0.59, 0.11));
	vec3 body = mix(u_waterColour.rgb * 1.2, vec3(0.9, 0.95, 1.0), smoothstep(0.25, 0.8, light)) * lit;
	vec3 colour = mix(body, sky, clamp(0.3 + fresnel, 0.0, 1.0));
	vec3 sun = normalize(u_sun.xyz);
	float glint = pow(clamp(dot(reflect(-sun, normal), towardsEye), 0.0, 1.0), 120.0) * smoothstep(0.0, 0.1, sun.z);
	return colour + sunColour(sun.z) * (3.0 * glint);
}
