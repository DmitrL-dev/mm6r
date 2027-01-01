$input v_color0, v_texcoord0

// A slight relief in the painted highlights picks up directional light.
// Only the picture contributes coverage. No extra layer over its frame.

#include <bgfx_shader.sh>

SAMPLER2D(s_texture, 0);
uniform vec4 u_portrait[9];
// 0: ambient RGB, night; 1: key RGB, lightning; 2: key direction, cloud cover
// 3: rain, snow, dust, mist; 4: aurora, rainbow, north across the face, sunset
// 5: seconds, wind, per-seat seed, starlight; 6: source and screen texel sizes
// 7: degrees Celsius, humidity, retained moisture, frost
// 8: heat stress, open sky, signed crosswind, condensation

float grain(vec2 p)
{
	vec3 h = fract(vec3(p.xyx) * vec3(0.1031, 0.11369, 0.13787));
	h += dot(h, h.yzx + 19.19);
	return fract((h.x + h.y) * h.z);
}

float lightness(vec2 uv)
{
	vec4 colour = texture2D(s_texture, uv);
	return dot(colour.rgb, vec3(0.25, 0.62, 0.13)) * colour.a;
}

// A wet lock of hair catches a moving bead of light as the water runs down.
float runoff(vec2 uv, float seconds, float wind, float seed)
{
	vec2 cells = vec2(uv.x - uv.y * wind * 0.08, uv.y) * vec2(11.0, 4.0);
	cells.x += seed;
	float lane = grain(vec2(floor(cells.x), seed));
	cells.y -= seconds * (0.51 + lane * 0.75) + lane * 7.0;
	float drop = grain(floor(cells));
	vec2 p = fract(cells) - vec2(0.24 + drop * 0.52, 0.64);
	float bead = 1.0 - smoothstep(0.025, 0.16, length(p * vec2(1.0, 2.9)));
	float trail = (1.0 - smoothstep(0.02, 0.10, abs(p.x))) * smoothstep(-0.62, 0.0, p.y);
	return smoothstep(0.33, 0.76, drop) * (bead + 0.32 * trail * (1.0 - smoothstep(0.0, 0.08, p.y)));
}

void main()
{
	vec2 uv = v_texcoord0;
	vec4 source = texture2D(s_texture, uv);
	vec2 pixel = max(u_portrait[6].xy, u_portrait[6].zw);
	vec2 dx = vec2(pixel.x, 0.0);
	vec2 dy = vec2(0.0, pixel.y);
	vec2 relief = vec2(lightness(uv - dx) - lightness(uv + dx),
	                   lightness(uv + dy) - lightness(uv - dy));
	vec2 p = vec2(uv.x - 0.5, 0.5 - uv.y) * 2.0;
	float edge = smoothstep(0.30, 1.0, dot(p, p));
	float exposed = smoothstep(0.32, 0.83, length(p * vec2(1.02, 0.90)));
	vec3 normal = normalize(vec3(0.83 * p + 0.53 * relief, 1.0 - 0.62 * edge));
	vec3 key = u_portrait[2].xyz;
	float incidence = max(dot(key, normal), 0.0);
	float flash = u_portrait[1].w;
	float night = u_portrait[0].w;
	float cloud = u_portrait[2].w;
	float rain = u_portrait[3].x;
	float snow = u_portrait[3].y;
	float dust = u_portrait[3].z;
	float mist = u_portrait[3].w;
	float seconds = u_portrait[5].x;
	float seed = u_portrait[5].z;
	float humidity = u_portrait[7].y;
	float damp = u_portrait[7].z;
	float frost = u_portrait[7].w;
	float heat = u_portrait[8].x;
	float sky = u_portrait[8].y;

	vec3 colour = source.rgb * (u_portrait[0].rgb + u_portrait[1].rgb * incidence);
	float ridge = smoothstep(0.04, 0.42, length(relief));
	float gleam = edge * (0.32 + ridge * 0.68);
	float rim = gleam * max(dot(vec3(normal.xy, -normal.z), key), 0.0);
	colour += u_portrait[1].rgb * (0.34 + u_portrait[4].w * 0.22) * rim;
	colour += vec3(0.17, 0.22, 0.32) * flash * (0.22 + 0.78 * incidence) * (0.33 + gleam);
	colour += vec3(0.07, 0.10, 0.15) * (mist + 0.32 * cloud) * (0.27 + edge * 0.73);
	colour += vec3(0.10, 0.047, 0.013) * dust * (1.0 - night) * (0.22 + gleam);

	// Moonlit pin glints and reflected northern light on the crown and hair.
	float crown = smoothstep(-0.25, 0.85, normal.y + 0.50 * u_portrait[4].z * normal.x);
	float ribbon = 0.86 + 0.14 * sin(uv.x * 9.0 + seconds * 0.48 + seed);
	colour += vec3(0.025, 0.145, 0.105) * u_portrait[4].x * ribbon * crown * (gleam + 0.24);
	colour += vec3(0.045, 0.073, 0.125) * u_portrait[5].w * crown * (gleam + ridge * 0.26);

	// Protect eyes, cuts, magical effects and pale paint. A little colour
	// comes to warm midtones on the cheeks; heat brings a sheen to the brow.
	float red = source.r - source.g;
	float skin = smoothstep(0.025, 0.17, source.r - source.b)
	           * smoothstep(0.09, 0.35, source.g) * (1.0 - smoothstep(0.69, 0.91, source.g));
	// The painted cheeks are redder than the brow. Admit those tones
	// only below the eyes and to either side of the mouth.
	vec2 cheek = vec2((abs(p.x) - 0.37) * 3.8, (p.y + 0.18) * 4.2);
	float blush = skin * (1.0 - smoothstep(0.34, 0.54, red)) * (1.0 - smoothstep(-0.22, -0.10, p.y))
	            * (1.0 - smoothstep(0.1, 1.0, length(cheek)));
	float chill = 1.0 - smoothstep(-18.0, 15.0, u_portrait[7].x);
	float warmth = smoothstep(14.0, 36.0, u_portrait[7].x);
	colour += vec3(0.068, -0.014, 0.004) * blush * chill * (0.82 + 0.18 * sky * u_portrait[5].y);
	colour += vec3(0.076, 0.010, -0.018) * blush * warmth;
	float brow = skin * (1.0 - smoothstep(0.16, 0.34, red)) * smoothstep(0.24, 0.52, p.y)
	           * (1.0 - smoothstep(0.17, 0.59, abs(p.x)));
	colour += vec3(0.11, 0.096, 0.073) * heat * brow * (0.3 + humidity) * (0.18 + ridge) * (0.35 + incidence);

	float wet = max(damp, 0.27 * u_portrait[8].w);
	if (rain > 0.001 || wet > 0.001 || u_portrait[4].y > 0.001)
	{
		// The wind blows towards the sheltered cheek. Under a roof the
		// water already on the temples still runs down as the skin dries.
		float wind = u_portrait[8].z;
		float fresh = rain * (1.0 - 0.72 * smoothstep(0.04, 0.58, p.x * wind));
		float drain = 0.60 * smoothstep(0.45, 0.85, damp) * smoothstep(0.18, 0.48, uv.y) * (1.0 - frost);
		float bead = runoff(uv, seconds, wind, seed) * max(exposed, 0.90 * blush);
		float glint = ridge * (0.15 + 0.85 * exposed) * (0.4 + 0.6 * incidence);
		colour *= 1.0 - 0.104 * wet * exposed;
		colour += vec3(0.125, 0.15, 0.17) * wet * glint;
		colour += vec3(0.13, 0.18, 0.23) * (max(fresh, drain) * bead + 0.37 * fresh * glint);
		vec3 spectrum = 0.5 + 0.5 * cos(vec3(0.0, 2.1, 4.2) + normal.x * 4.0 + normal.y * 3.0);
		colour += 0.095 * spectrum * u_portrait[4].y * glint;
	}
	if (snow > 0.001 || frost > 0.001)
	{
		// Snow settles on upward-facing contours; reflected light comes from below.
		float powder = grain(floor(uv * vec2(33.0, 45.0)) + seed);
		float ledge = smoothstep(0.06, 0.34, relief.y + 0.21 * p.y);
		float flakes = exposed * ledge * smoothstep(0.46, 0.94, powder);
		colour = mix(colour, vec3(0.87, 0.93, 1.0), 0.48 * snow * flakes);
		float rime = exposed * ridge * (0.35 + 0.65 * powder) * (0.46 + 0.54 * crown);
		colour = mix(colour, vec3(0.76, 0.87, 0.98), 0.41 * frost * rime);
		colour += vec3(0.095, 0.12, 0.15) * snow * max(-normal.y, 0.0);
	}
	// Retain the expression's contrast even during a lightning flash.
	colour = mix(source.rgb, colour, 0.78 + 0.22 * exposed);
	// Roll off added highlights before they clip. White paint stays white,
	// and bright parts of a cheek remain distinct from the light on its edge.
	vec3 knee = max(source.rgb, vec3_splat(0.74));
	vec3 excess = max(colour - knee, vec3_splat(0.0));
	vec3 room = vec3_splat(1.0) - knee;
	colour = min(colour, knee) + excess * room / max(room + excess, vec3_splat(0.001));
	gl_FragColor = vec4(clamp(colour, vec3_splat(0.0), vec3_splat(1.0)), source.a) * v_color0;
}
