#ifndef MM6R_WIND_SH
#define MM6R_WIND_SH

// One wind for the grass, the trees and the shadows they cast. The depth
// maps bend their casters with these same functions, so a shadow never
// parts from its leaf.
//
// The seconds repeat every hour (render::waterSeconds). Every frequency is
// a whole number of turns an hour, so nothing jumps then. The waves keep
// their bearings on the map: turned with the wind, a small change of
// direction would sweep the distant crests across the land.

// Gusts crossing the land, some 700 to 1500 units from crest to crest.
// 0 in a lull, 1 where a gust is at its height.
float windGust(vec2 at, float seconds)
{
	float a = sin(dot(at, vec2(0.0037, 0.0021)) - seconds * 0.8377580);
	float b = sin(dot(at, vec2(-0.0019, 0.0056)) - seconds * 0.5235988);
	float c = sin(dot(at, vec2(0.0094, -0.0043)) - seconds * 1.3439035);
	float g = 0.5 + 0.24 * a + 0.17 * b + 0.09 * c;
	return g * g * (3.0 - 2.0 * g);
}

// How far a point of a blade is carried, `height` from 0 at the root to 1
// at the tip. A bent blade is no longer than an upright one: its tip sinks.
vec3 grassWind(vec2 at, float height, vec2 wind, float seconds)
{
	float strength = min(length(wind), 1.4);
	float gust = windGust(at, seconds);
	float flutter = sin(dot(at, vec2(0.071, 0.043)) - seconds * 4.7123890);
	flutter += 0.43 * sin(dot(at, vec2(-0.113, 0.087)) + seconds * 7.8539816);
	vec2 push = wind * (2.4 + 7.2 * gust);
	push += (vec2(0.91, 0.56) + 0.6 * wind) * (flutter * (0.3 + 1.5 * strength * gust));
	// In a storm the blades lie over. They do not stretch.
	push *= inversesqrt(1.0 + dot(push, push) / 260.0);
	float bend = height * height;
	return vec3(push * bend, -min(0.034 * dot(push, push), 5.0) * bend);
}

// The ring of the ground cover a patch belongs to, from u_uvOffset.w:
// -2 full tufts, -2.25 the sward between them, -2.5 distant clumps.
// Each leaves by sinking out of sight before its patches are dropped
// (SpriteBillboards), and the distant clumps rise while the tufts sink.
// In the sward every root has a distance of its own, `reach`.
float coverDrop(float ring, vec2 at, float away, float reach, bool stone)
{
	float clump = sin(at.x * 0.013) * sin(at.y * 0.023);
	if (ring < -2.4)
	{
		float risen = smoothstep(760.0 + clump * 120.0, 1240.0 + clump * 120.0, away);
		return 46.0 * (1.0 - risen) + 60.0 * smoothstep(3060.0 + clump * 240.0, 3900.0, away);
	}
	if (ring < -2.1)
	{
		return 18.0 * smoothstep(0.78 * reach, reach, away);
	}
	// Delay short grass without steepening the fastest descent or shifting stones.
	float start = stone ? 630.0 + clump * 320.0 : 850.0 + clump * 100.0;
	return 40.0 * smoothstep(start, 1490.0, away);
}

// A tree or a bed of flowers standing at `root`. `give` is how far, in map
// units, the wind may carry this point with the whole stem (x), with its
// limb (y) and as a single leaf (z). Limbs and leaves take their phase from
// where they are, so neighbours move together without moving alike and no
// spray comes off the twig that bears it.
vec3 plantWind(vec3 root, vec3 at, vec3 give, vec2 wind, float seconds)
{
	float strength = min(length(wind), 1.4);
	float gust = windGust(root.xy, seconds);
	float own = dot(root.xy, vec2(0.0137, 0.0219));
	// The stem leans with a gust and swings back at a beat of its own.
	vec2 lean = wind * (0.26 + 0.86 * gust + 0.15 * sin(seconds * 1.5707963 + own));
	lean += vec2(-wind.y, wind.x) * (0.17 * sin(seconds * 1.2217305 + 1.7 * own));
	vec3 move = vec3(lean * give.x, 0.0);

	float limb = dot(at, vec3(0.031, 0.027, 0.019));
	vec3 swing = vec3(wind * (0.55 * sin(seconds * 2.2689280 + limb)),
	                  0.8 * strength * sin(seconds * 2.6179939 + 1.3 * limb));
	move += swing * (give.y * (0.35 + 0.65 * gust));

	// Even in a lull a leaf is never quite still.
	float leaf = dot(at, vec3(0.29, 0.37, 0.23));
	vec3 shiver = vec3(sin(seconds * 7.8539816 + leaf), sin(seconds * 9.4247780 + 1.31 * leaf),
	                   sin(seconds * 6.2831853 - 0.83 * leaf));
	return move + shiver * (give.z * (0.10 + strength * (0.22 + 0.78 * gust)));
}

#endif // MM6R_WIND_SH
