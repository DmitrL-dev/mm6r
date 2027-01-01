$input v_texcoord0, v_world, v_shade, v_face, v_range

// Original look: the texture as is; transparent texels are cut out. With
// u_lighting.y set, the original's indoor lighting darkens it
// (assets/indoor_lighting.h has the same formula). A light of a sector's
// list lights a face of that sector alone, and only from in front of its
// plane (read from the exe, 0x493a90; v_face: the plane's normal and the
// sector counted from 1, 0 for any). u_color tints the result
// (white for faces; debug lines use a white texture). Outdoors what lies
// beyond the square the party walks fades into the fog (assets/outdoor_lighting.h),
// and all into the map's own fog by the view depth (rules/weather.h).
// u_reach draws a red line where a sphere meets the face (a spell's reach).
// Outdoors with u_daylight.w set, our own light in place of the darkness of
// the hour: the sky's light, and the sun's or the moon's by how the face
// (v_face.xyz) turns to it (assets::daylit); the lights near add theirs.
// With u_shadow.x set, what something stands in front of towards that light
// takes none of its direct light (render/shadow_map.h): the depth of the
// first of the squares that holds the point, compared at four places a
// texel apart (in Modern nine in the finest square, see shadowAxis, and four
// half a texel out in the others); the point is moved off its face by a
// texel or so along the face's normal and towards the light, so that a face
// does not shade itself.
// A sprite takes the shadow of one point (u_shadowPoint), between its tint
// in the shadow (u_shade) and in the light (u_color). With u_shadow.z set,
// the clouds of the sky (clouds.sh) shade that light too where they stand
// on its way: the ground under a cloud before the sun gets the sky's light
// alone, as under a house.

#include <bgfx_shader.sh>

#include "frame_data.sh"
#include "clouds.sh"
#include "sky.sh"
#include "still_water.sh"
#include "water.sh"
#include "windows.sh"
#include "clue.sh"
#include "room_window.sh"
#include "ground.sh"
#include "weathering.sh"
#include "wind.sh"

// A lookup with the screen's slopes given. For OpenGL (GLSL 1.20) shaderc
// names it textureGradARB, which no driver knows, and the shader does not
// compile (ADR-0019); nor may the level be left to the lookup, inside
// branches it is undefined (the textures came out blurred). There the level
// is found from the same slopes, the texture's mip filtering without its
// anisotropy.
#if BGFX_SHADER_LANGUAGE_GLSL
float gradLevel(vec2 _dPdx, vec2 _dPdy, vec2 _size)
{
	vec2 across = _dPdx * _size;
	vec2 down = _dPdy * _size;
	return max(0.0, 0.5 * log2(max(max(dot(across, across), dot(down, down)), 1e-8)));
}
#define gradLookup(_sampler, _coord, _dPdx, _dPdy) \
	texture2DLod(_sampler, _coord, gradLevel(_dPdx, _dPdy, vec2(textureSize(_sampler, 0))))
#else
#define gradLookup(_sampler, _coord, _dPdx, _dPdy) texture2DGrad(_sampler, _coord, _dPdx, _dPdy)
#endif

#define MAX_LIGHTS 32
#define MAX_FIRE_LIGHTS 16

SAMPLER2D(s_texture, 0);
SAMPLER2DSHADOW(s_shadow0, 1);
SAMPLER2DSHADOW(s_shadow1, 2);
SAMPLER2DSHADOW(s_shadow2, 3);
SAMPLER2DSHADOW(s_shadow3, 4);
SAMPLER2D(s_reflection, 5);
SAMPLER2D(s_shore, 6);
SAMPLER2D(s_textureHeld, 8);  // s_texture held at its edges both ways
SAMPLER2D(s_textureHeldU, 9); // across u alone
SAMPLER2D(s_textureHeldV, 10); // across v alone
SAMPLER2DSHADOW(s_fireShadow, 11); // the depth round our fires (render/fire_shadows.h)
SAMPLER2D(s_material, 12); // pool bottom or tangent normal xy, roughness, metalness (window: glass coverage)
SAMPLER2D(s_detail, 14);
uniform vec4 u_color;
uniform vec4 u_roomOutside;
uniform vec4 u_roomGlass;
uniform vec4 u_uvOffset; // w: 1 pool, 2 material, 3 gravel, 4 window, 5 paving, 6 verge, -0.75 skinned mesh
// Material variants: 2.125 added door, 2.25 original door, 2.375 added frame, 2.5 trim, 2.75 carriage.
uniform vec4 u_lighting;                    // x: light count, y: 1 to light, z: depth of full darkness,
                                            // w: uniform darkness (0 or more) instead of the depth term
// The lights, their brightness and our fires' lights and colours: frame_data.sh.
uniform vec4 u_fireCount;                    // x: how many
uniform vec4 u_fireShadow;                   // x: how many cast shadows, y: a texel of the atlas,
                                             // z: how far a side sees, w: 1 if the atlas's rows run from the bottom
uniform vec4 u_firePoint;                    // a sprite: xyz its middle, w its size (0: not a sprite)
uniform vec4 u_fog;                         // rgb: the fog over the neighbouring maps, w: 1 to draw it
uniform vec4 u_fogEdge;                     // x: the edge, y: the depth (assets::fogShare)
uniform vec4 u_mist;                        // rgb: the map's fog, w: its share beyond its end (0: none)
uniform vec4 u_mistRange;                   // x: where it begins, y: where it is whole
// Only in a windowed visit (ambient.w = -1, daylight.w = 0), the three
// xyz vectors below carry the opening centre, incident linear light and
// room limits (recess y, partition y or negative arch half-span, deck z).
// The vectors of the sky and the clouds, free without either, carry the rest
// of the room's light, linear (RoomDaylight in indoor_scene.h):
#define ROOM_BEAM_WAY u_sun    // xyz: towards the sun or the moon, w: half the room's width, 0 without a beam
#define ROOM_BEAM u_moon       // rgb: its light behind the glass, w: from the lower windows up to the upper row
#define ROOM_FILL u_moonLight  // rgb: what the walls return, w: the host's share of it
#define ROOM_ROSE u_skyPlane   // the round window: its plane y, middle z, radius (0: none), the way it faces
uniform vec4 u_daylight;                   // xyz: towards the sun or the moon, w: 1 for our own light
uniform vec4 u_direct;                      // rgb: its light on a face turned to it, w: modern rendering
uniform vec4 u_ambient;                     // rgb: the sky's light, w: terrain
uniform vec4 u_reach;                       // xyz: a sphere's centre, w: its radius (0: none)
uniform vec4 u_reachWave;                   // x: the seconds its waves run by
uniform vec4 u_shadow;                      // x: 1 to shade, y: a texel in texture coordinates,
                                             // z: cloud shadows, w: how far the depth shadows have faded
uniform vec4 u_shadowTexel;                 // a texel of each square in map units
// From the world to each square's texture and depth: frameShadowMtx (frame_data.sh).
uniform vec4 u_shadowPoint;                 // xyz: a sprite's point, w: 1 to take its shadow
uniform vec4 u_shade;                       // rgb: a sprite's tint in the shadow
uniform vec4 u_clip;                        // x: 1 to draw nothing below the height y (the mirrored world)
uniform vec4 u_shore;                       // x: 1 if s_shore holds how far the land is, y: its full value in map
                                            // units, z: half the terrain's width, w: 1 drawing the ground
                                            // (red: the distance from the water's edge, seaward above 0.5)
uniform vec4 u_reflect;                     // x: -1 bedrock, 1 mirrored world, yz: 1 over the view's
                                            // size in pixels, w: the water's level it is mirrored at

// The shadowed fires (render::kShadowedFires, the atlas's rows) and the sides
// of each (its columns).
#define FIRE_SHADOW_ROWS 16
#define FIRE_SHADOW_SIDES 6

// Where in the atlas a point lies that the fire of row `place` sees at `seen`
// (the point less the fire's place) on side `side` of its cube (+x, -x, +y, -y,
// +z, -z): the point across, up and along the side's way as the side's view sees
// it, through its perspective, into the side's square (render::fireShadowPlace
// has the same).
vec2 fireSquare(float place, int side, vec3 seen)
{
	vec3 way = side == 0 ? vec3(-seen.y, seen.z, seen.x)
	         : (side == 1 ? vec3(seen.y, seen.z, -seen.x)
	         : (side == 2 ? vec3(seen.x, seen.z, seen.y)
	         : (side == 3 ? vec3(-seen.x, seen.z, -seen.y)
	         : (side == 4 ? vec3(seen.y, seen.x, seen.z) : vec3(-seen.y, seen.x, -seen.z)))));
	vec2 seenAt = way.xy * (u_fireShadow.z / way.z);
	bool fromBottom = u_fireShadow.w > 0.5;
	float row = fromBottom ? float(FIRE_SHADOW_ROWS - 1) - place : place;
	float flip = fromBottom ? 1.0 : -1.0;
	return vec2((float(side) + 0.5 + 0.5 * seenAt.x) / float(FIRE_SHADOW_SIDES),
	            (row + 0.5 + 0.5 * flip * seenAt.y) / float(FIRE_SHADOW_ROWS));
}

// 1 where `fire` (its place and reach, its shadows in row `place` of the atlas)
// sees `world` (of a face `normal`, or zero), 0 in its shadow: the side of its
// cube the point lies on, four samples half a texel apart there of the distance
// kept, as a share of its reach (that of render::fireShadowReach), against the
// point's own; the same whichever side sees a point, so that no seam shows where
// two meet. The point is pushed off its face and towards the fire a little, the
// more the farther, so that a face does not shade itself.
float fireSeen(vec4 fire, float place, vec3 world, vec3 normal)
{
	vec3 off = world - fire.xyz;
	float away = length(off);
	vec3 lifted = world - off / max(away, 0.001) * (1.0 + away * 0.01);
	if (dot(normal, normal) > 0.0001)
	{
		lifted += normalize(normal) * (1.0 + away * 0.006);
	}
	// The side by the point looked up, not the one on the face: pushed off
	// the face it can cross into the next side, and its samples would then
	// reach past its side's square into the next one's (thin dark lines
	// along where two sides meet).
	vec3 seen = lifted - fire.xyz;
	vec3 size = abs(seen);
	int side = size.x >= size.y && size.x >= size.z ? (seen.x >= 0.0 ? 0 : 1)
	         : (size.y >= size.z ? (seen.y >= 0.0 ? 2 : 3) : (seen.z >= 0.0 ? 4 : 5));
	vec3 at = vec3(fireSquare(place, side, seen), length(seen) / max(fire.w, 12.0));
	float t = u_fireShadow.y * 0.5;
	float lit = shadow2D(s_fireShadow, vec3(at.xy + vec2(-t, -t), at.z));
	lit += shadow2D(s_fireShadow, vec3(at.xy + vec2(t, -t), at.z));
	lit += shadow2D(s_fireShadow, vec3(at.xy + vec2(-t, t), at.z));
	lit += shadow2D(s_fireShadow, vec3(at.xy + vec2(t, t), at.z));
	return lit * 0.25;
}

// The old palettes, light colours and the scene passed to the finish shader
// are display-referred. Use matching gamma 2 transfers at the boundaries of
// the lighting calculation, retaining values above white for bloom.
vec3 linearLight(vec3 colour)
{
	return colour * colour;
}

struct Brdf
{
	vec3 viewDir;
	vec3 diffuse;
	vec3 f0;
	float noV;
	float alpha2; // squared GGX slope parameter, zero for the original lighting
	float f90;    // the reflectance at a grazing angle: 1 but where the surface is broken up
};

float schlickWeight(float cosine)
{
	float x = 1.0 - clamp(cosine, 0.0, 1.0);
	return x * x * x * x * x;
}

// GGX with height-correlated Smith visibility and Schlick Fresnel. Light
// strengths are measured on a white Lambertian surface at normal incidence,
// so the factor of pi in the incident irradiance cancels both BRDF divisors.
vec3 directResponse(Brdf m, vec3 n, vec3 lightDir, float noL, vec3 strand)
{
	vec3 h = m.viewDir + lightDir;
	h *= inversesqrt(max(dot(h, h), 1e-8));
	float noH = clamp(dot(n, h), 0.0, 1.0);
	float d = noH * noH * (m.alpha2 - 1.0) + 1.0;
	float view2 = m.noV * m.noV * (1.0 - m.alpha2) + m.alpha2;
	float light2 = noL * noL * (1.0 - m.alpha2) + m.alpha2;
	if (dot(strand, strand) > 0.5)
	{
		// The fibres are smoother along the lock than across it. Scale
		// the squared GGX widths reciprocally to keep their product.
		// The half-vector sees inverse widths, the two Smith terms see widths.
		float ratio = 2.0 - m.alpha2;
		float inv = 1.0 / ratio;
		vec3 along = vec3(dot(strand, h), dot(strand, m.viewDir), dot(strand, lightDir));
		vec3 normal = vec3(noH, m.noV, noL);
		vec3 across2 = max(vec3_splat(0.0), 1.0 - normal * normal - along * along);
		vec3 slopes = along * along * vec3(ratio, inv, inv) + across2 * vec3(inv, ratio, ratio);
		d = m.alpha2 * noH * noH + slopes.x;
		view2 = m.noV * m.noV + m.alpha2 * slopes.y;
		light2 = noL * noL + m.alpha2 * slopes.z;
	}
	float distribution = m.alpha2 / (d * d);
	float v = noL * sqrt(view2);
	float l = m.noV * sqrt(light2);
	float visibility = 0.5 / max(v + l, 1e-5);
	vec3 fresnel = m.f0 + (vec3_splat(m.f90) - m.f0) * schlickWeight(dot(m.viewDir, h));
	return ((1.0 - fresnel) * m.diffuse + fresnel * (distribution * visibility)) * noL;
}

// A low-frequency environment for maps without reflection probes. Polished
// surfaces see the brighter upper hemisphere along their reflection ray.
vec3 indirectResponse(Brdf m, vec3 n, float roughness, bool cornea)
{
	vec3 edge = max(vec3_splat(min(1.0 - roughness, m.f90)), m.f0);
	vec3 fresnel = m.f0 + (edge - m.f0) * schlickWeight(m.noV);
	vec3 ray = reflect(-m.viewDir, n);
	if (cornea && u_daylight.w > 0.5)
	{
		// The tear film sees a dark strip of land and the bright sky above
		// it. Filter their boundary over the projected curvature of the eye.
		// Direct highlights still come from the shadowed light, never the iris.
		float blur = 0.055 + 1.25 * sqrt(m.alpha2);
		float upper = smoothstep(-blur, blur, ray.z);
		float cloud = smoothstep(0.18, 0.9, u_clouds.x);
		vec3 dome = mix(vec3(0.85, 1.19, 1.68), vec3(1.17, 1.21, 1.25), cloud);
		float horizon = 1.0 - smoothstep(0.04, 0.70, ray.z);
		float forward = max(0.0, dot(ray, u_daylight.xyz));
		forward *= forward;
		dome += vec3(0.94, 0.78, 0.51) * (horizon + forward * (1.0 - cloud));
		// The bright haze around the sun gives each cornea its catchlight,
		// placed by the curvature of the eye and lost under an overcast sky.
		float halo = forward * forward;
		halo *= halo;
		halo *= halo;
		dome += vec3(7.2, 6.6, 5.7) * (halo * (1.0 - cloud));
		vec3 reflection = mix(vec3(0.18, 0.14, 0.11), dome, upper);
		return (1.0 - fresnel) * m.diffuse + fresnel * reflection;
	}
	float sky = 0.5 + 0.5 * ray.z;
	float environment = mix(0.32 + 1.26 * sky, 0.48, roughness);
	return (1.0 - fresnel) * m.diffuse + fresnel * environment;
}

// Broad diffuse light from the sky in front of the surface. Sample the
// same air as the background, without the disc or any cloud noise. The
// ambient light still supplies the energy, including fog and eclipses.
vec3 outdoorFill(vec3 n, vec3 ambient, vec3 inherited)
{
	float weight = smoothstep(-0.20, -0.025, u_sun.z);
	if (weight <= 0.0)
	{
		return inherited;
	}
	vec3 ray = normalize(vec3(n.xy, 0.16 + max(0.0, n.z)));
	// The night term in scatteredAir has zero weight in full daylight.
	float day = smoothstep(-0.12, 0.20, u_sun.z);
	float moonlight = day < 1.0 ? visibleMoonlight() : 0.0;
	vec3 dome = scatteredAir(ray, u_sun.xyz, moonlight, day);
	vec3 luma = vec3(0.2126, 0.7152, 0.0722);
	vec3 tint = clamp(dome / max(0.05, dot(dome, luma)), vec3_splat(0.52), vec3_splat(1.55));
	// Upward faces see more of the blue dome. The underside of eaves,
	// leaves and chins receives a weaker, warmer return from the ground.
	float upper = clamp(0.78 + 0.62 * n.z, 0.0, 1.0);
	vec3 fill = mix(vec3(0.67, 0.55, 0.43), 1.16 * mix(vec3_splat(1.0), tint, 0.60), upper);
	float low = 1.0 - smoothstep(0.02, 0.37, u_sun.z);
	float clear = (1.0 - u_clouds.x) * (1.0 - u_mist.w);
	// The sunward horizon stays warm while the opposite sky cools.
	// Keep its bearing on the sun even when the moon takes the shadows.
	float side = dot(n.xy, u_sun.xy) * clear;
	fill *= 1.0 + (0.14 + 0.18 * low) * side;
	vec3 base = mix(ambient, vec3_splat(dot(ambient, luma)), 0.42 * low * clear);
	return mix(inherited, base * fill, weight);
}

// outdoorFill includes the sky reflected by the ground. The sunlight
// landing there also returns to the underside of a leaf, sill or chin.
// Estimate it over the surrounding ground using the same average cloud
// transmission as outdoorBrightness, independent of the receiver's shadow.
vec3 groundSunlight(float normalZ)
{
	float sun = max(0.0, u_daylight.z) * smoothstep(0.0, 0.12, u_sun.z);
	float transmission = 1.0 - 0.92 * u_clouds.x;
	// Effective diffuse reflectance of mixed ground, reduced by the
	// same wetting as the terrain. The cosine-weighted lower hemisphere
	// subtends half the view of a wall, none of an upward plane.
	float dry = 1.0 - 0.35 * u_clouds.z;
	float groundView = clamp(0.5 - 0.5 * normalZ, 0.0, 1.0);
	return linearLight(u_direct.rgb) * (0.14 * dry * dry * sun * transmission * groundView);
}

// Keep the nearby town clear. On a long path the last hills still
// disappear into the horizon shared by land and water. A rising line of
// sight crosses less low haze. Leave the map's own fog profile intact.
float airExtinction(vec3 direction, float range)
{
	float day = smoothstep(-0.20, -0.025, u_sun.z);
	// Follow the afterglow in scatteredAir. Keep more of the horizon's
	// colour along a low sun's path, fading back to clear air by day.
	day *= mix(0.65, 1.0, smoothstep(0.02, 0.32, u_sun.z));
	float particles = max(max(u_atmosphere.x, u_atmosphere.y), max(u_atmosphere.z, u_atmosphere.w));
	float clear = day * (1.0 - 0.48 * u_clouds.x) * (1.0 - smoothstep(0.03, 0.65, max(particles, u_mist.w)));
	float density = mix(0.000044, 0.000092, smoothstep(2200.0, 17000.0, range));
	density *= 1.0 - 0.42 * smoothstep(0.04, 0.48, direction.z);
	return mix(0.000092, density, clear);
}

// Project the finite pane onto the service opening. Its frame, counter
// and lintel mask the light well before it reaches the back of the niche.
float roomAperture(vec3 p, vec3 toPane)
{
	float depth = p.y - u_ambient.x;
	float along = max(1.0, -toPane.y);
	float t = clamp((depth + 14.0) / along, 0.0, 1.0);
	vec2 at = p.xz + t * toPane.xz;
	vec2 spread = vec2(2.0, 2.0) + t * vec2(72.0 * abs(toPane.x) / along, 67.0);
	vec2 clearance = vec2(112.0 - abs(at.x), min(at.y - 86.0, 222.0 - at.y));
	if (u_ambient.y < 0.0 && depth > 0.0)
	{
		// Court: open down to the floor. Follow the two circular arcs
		// of courtGate, tangent to the jambs at the spring.
		float span = -u_ambient.y;
		vec2 radial = vec2(abs(at.x) + span * (7.0 / 18.0), max(0.0, at.y - 164.0));
		clearance = vec2(span * (25.0 / 18.0) - length(radial), at.y);
	}
	vec2 visible = smoothstep(-spread, spread, clearance);
	float gap = mix(1.0, visible.x * visible.y, smoothstep(0.0, 5.0, depth));
	if (u_ambient.y > 0.0)
		gap *= smoothstep(u_ambient.y, u_ambient.y + 96.0, p.y);
	return gap * (1.0 - smoothstep(u_ambient.z - 28.0, u_ambient.z, p.z));
}

vec3 roomLight(vec3 world, Brdf m, vec3 n, float roughness, float metalness,
               vec3 indirect, vec3 local, float shadow, bool host, vec3 strand)
{
	vec3 toPane = u_daylight.xyz - world;
	float distance2 = max(1.0, dot(toPane, toPane));
	vec3 l = toPane * inversesqrt(distance2);
	float aperture = roomAperture(world, toPane);
	float fall = abs(l.x) / (1.0 + distance2 / (380.0 * 380.0));
	vec3 incident = u_direct.rgb * (aperture * fall);

	// A broad source softens the terminator on skin and cloth. Keep the
	// glossy reflection on the curved cornea tied to the actual window.
	float cosine = dot(n, l);
	float facing = max(0.0, cosine);
	float wrap = max(0.0, cosine + 0.32) / 1.32;
	Brdf pane = m;
	pane.alpha2 = max(m.alpha2, 0.018);
	if (host && metalness == 0.0)
	{
		// The tear film lowers reflectance further. Keep the face and throat's
		// reflectance as the upper bound and preserve (1-F) * diffuse.
		float film = 1.0 - smoothstep(0.50, 0.84, roughness);
		float f0 = min(m.f0.x, 0.04 - 0.02 * film);
		pane.f0 = vec3_splat(f0);
		pane.diffuse *= (1.0 - m.f0.x) / (1.0 - f0);
		// A pane of half-height 67 spreads the half-vector by roughly
		// half its angular radius. Add that variance to the GGX lobe.
		float spread = 0.25 * (67.0 * 67.0) / (distance2 + 67.0 * 67.0);
		pane.alpha2 = mix(pane.alpha2, 1.0, spread * film);
	}
	vec3 response = directResponse(pane, n, l, facing, strand);
	response += m.diffuse * (wrap - facing);
	if (host && metalness > 0.0)
	{
		float gloss = 1.0 - smoothstep(0.31, 0.46, roughness);
		float glint = max(0.0, dot(reflect(-m.viewDir, n), l));
		response += m.f0 * (gloss * facing * pow(glint, 14.0));
	}

	// Local lamps and bounce stay warm after sunset. Fire occlusion can
	// dim the warm bounce but cannot switch off the independent window.
	// Out in the room the walls return what its own windows and fires give.
	// There every pane is a light of its own (fireLight), and this one alone
	// is left to the recess behind the counter.
	float above = 0.5 + 0.5 * n.z;
	float recess = smoothstep(0.0, 136.0, world.y - u_ambient.x);
	float within = smoothstep(u_ambient.x - 140.0, u_ambient.x + 10.0, world.y);
	vec3 amber = vec3(1.22, 0.96, 0.71);
	vec3 bounce = host ? amber * 0.32 + ROOM_FILL.rgb * ROOM_FILL.w : mix(ROOM_FILL.rgb, amber * 0.25, within);
	float lamps = host ? 0.78 : mix(0.30, 0.58, within);
	vec3 returned = indirect * bounce * ((0.78 + 0.38 * above) * (1.0 - 0.32 * recess)) + local * amber * lamps;
	return returned * (1.0 - 0.32 * shadow) + incident * within * (response + indirect * 0.13);
}

// What of a pane's light finds its way past the deck between the storeys,
// through the opening of a partition and up to the recess of the counter.
float paneOpen(vec3 world, vec3 pane)
{
	float open = 1.0 - smoothstep(u_ambient.x - 140.0, u_ambient.x + 10.0, world.y);
	float deck = u_ambient.z - 10.0;
	if (ROOM_BEAM.w > 300.0 && (world.z - deck) * (pane.z - deck) < 0.0)
	{
		return 0.12 * open;
	}
	float wall = u_ambient.y - 10.0;
	if (u_ambient.y > 0.0 && world.z < deck && (world.y - wall) * (pane.y - wall) < 0.0)
	{
		vec3 at = mix(world, pane, (wall - world.y) / (pane.y - world.y));
		open *= (1.0 - smoothstep(152.0, 190.0, abs(at.x))) * (1.0 - smoothstep(270.0, 308.0, at.z));
	}
	return open;
}

// The light of a lit window, which faces along a bearing, at the point
// `towards` short of its middle. xyz: the way to the part of the pane that
// counts most there, w: the share of its light that arrives on a face turned
// that way. Nothing behind its wall (assets/fire_light.cpp, paneShare).
// `mark` holds the bearing and the kind of its glass (frame_data.sh).
vec4 windowGlow(vec3 towards, float mark, float reach)
{
	float kind = floor(mark / 8.0);
	float bearing = mark - 4.0 - 8.0 * kind;
	vec2 size = kind < 0.5 ? vec2(40.0, 50.0) : (kind < 1.5 ? vec2(72.0, 67.0) : vec2(69.0, 69.0));
	float area = 4.0 * size.x * size.y;
	vec3 outward = vec3(cos(bearing), sin(bearing), 0.0);
	vec3 right = vec3(-outward.y, outward.x, 0.0);
	if (dot(towards, outward) >= 0.0)
	{
		return vec4(0.0, 0.0, 1.0, 0.0);
	}
	vec3 beside = right * clamp(-dot(towards, right), -size.x, size.x) + vec3(0.0, 0.0, clamp(-towards.z, -size.y, size.y));
	vec3 way = towards + 0.5 * beside;
	float distance2 = dot(way, way);
	way *= inversesqrt(max(distance2, 0.0001));
	float rim = 1.0 - dot(towards, towards) / (reach * reach);
	return vec4(way, rim * rim * max(-dot(way, outward), 0.0) * area / (3.14159 * distance2 + area));
}

// Our fires' light on `world` of a face `normal` (zero: a sprite, by half),
// added over the rest (assets/fire_light.h has the same formula), in their
// shadows none; in w how deep in a fire's shadow it lies (its falloff where
// the fire does not see it), by which the rest of its light dims, so that a
// shadow stands out (the user's wish). A sprite's point (`reach` its size)
// is taken towards each fire by its size, so that its own shadow does not
// shade it.
vec4 fireLight(vec3 world, vec3 face, vec3 normal, float reach, Brdf material)
{
	vec3 sum = vec3_splat(0.0);
	float dark = 0.0;
	float length2 = dot(normal, normal);
	for (int i = 0; i < MAX_FIRE_LIGHTS; ++i)
	{
		if (float(i) >= u_fireCount.x)
		{
			break;
		}
		vec4 fire = frameFireLight(i);
		vec3 towards = fire.xyz - world;
		float away = length(towards);
		if (away < fire.w)
		{
			float fall = 1.0 - away / fire.w;
			float arriving = fall * fall;
			vec3 lightDir = towards / max(away, 0.001);
			vec4 emission = frameFireColour(i);
			if (emission.w > 0.5)
			{
				vec4 glow = windowGlow(towards, emission.w, fire.w);
				lightDir = glow.xyz;
				arriving = glow.w;
				if (u_ambient.w < -0.5)
				{
					arriving *= paneOpen(world, fire.xyz);
				}
			}
			// Surface grain can tilt the shading normal past the horizon.
			// Keep the shadow test and its bias on the geometric face or a
			// single scratch can switch off the ambient light on a tabletop.
			bool front = dot(face, face) < 0.0001 || dot(face, lightDir) > 0.0;
			float facing = length2 > 0.0001 ? max(dot(normal * inversesqrt(length2), lightDir), 0.0) : 0.5;
			float seen = 1.0;
			if (front && emission.w < -0.5)
			{
				float place = floor(-0.5 - emission.w);
				seen = fireSeen(fire, place, world + lightDir * min(reach, away * 0.8), face);
				float coverage = u_ambient.w < -0.5 ? smoothstep(0.0, 0.25, facing) : 1.0;
				dark = max(dark, sqrt(fall) * (1.0 - seen) * coverage);
			}
			if (material.alpha2 > 0.0)
			{
				sum += linearLight(emission.rgb) * (arriving * seen) * directResponse(material, normal, lightDir, front ? facing : 0.0, vec3_splat(0.0));
			}
			else
			{
				sum += emission.rgb * (arriving * (facing * seen));
			}
		}
	}
	return vec4(sum, dark);
}

// How much of the rest of the light stays deep in a fire's shadow.
#define FIRE_SHADOW_KEEPS 0.3

// How much of a point's shadow its square gives: all of it inside, none past
// its edge. In Modern the last tenth of the square's reach hands over to the
// next, coarser one (kShadowBlend), so no line crosses the grass where the
// shadows change their sharpness.
float squareShare(vec4 at)
{
	vec2 inset = min(at.xy, 1.0 - at.xy);
	float band = u_direct.w > 0.5 ? 0.05 : 0.0101;
	return at.z < 1.0 ? smoothstep(0.01, band, min(inset.x, inset.y)) : 0.0;
}

#define SHADOW_TAPS(s, at, d) mix(0.25 * ( \
	shadow2D(s, vec3(at.xy + vec2(-d, -d), at.z)) + shadow2D(s, vec3(at.xy + vec2(d, -d), at.z)) + \
	shadow2D(s, vec3(at.xy + vec2(-d, d), at.z)) + shadow2D(s, vec3(at.xy + vec2(d, d), at.z))), 1.0, u_shadow.w)

// Modern: an even ramp from light to shade. Each lookup already blends two
// texels, so four of them a whole texel out leave a plateau in the middle of
// the ramp, which drew a second, ghostly outline beside every shadow. Nine
// lookups placed between the texels weigh five of them each way as one tent.
// `_place` is a coordinate in texels: where the three lookups of an axis lie
// (in texels from the texture's edge) and how much each counts, of 12.
void shadowAxis(float _place, out vec3 _taps, out vec3 _weights)
{
	float base = floor(_place + 0.5);
	float part = _place + 0.5 - base;
	_weights = vec3(4.0 - 3.0 * part, 7.0, 1.0 + 3.0 * part);
	_taps = vec3(-2.0, 0.0, 2.0) + vec3(3.0 - 2.0 * part, 3.0 + part, part) / _weights + base - 0.5;
}

#define SHADOW_ROW(_map, _taps, _v, _z, _weights) dot(_weights, vec3( \
	shadow2D(_map, vec3(_taps.r, _v, _z)), shadow2D(_map, vec3(_taps.g, _v, _z)), \
	shadow2D(_map, vec3(_taps.b, _v, _z))))

#define SHADOW_TENT(_map, _at, _u, _v, _wu, _wv) mix(dot(_wv, vec3( \
	SHADOW_ROW(_map, _u, _v.r, _at.z, _wu), SHADOW_ROW(_map, _u, _v.g, _at.z, _wu), \
	SHADOW_ROW(_map, _u, _v.b, _at.z, _wu))) / 144.0, 1.0, u_shadow.w)

// How much of the light the clouds let through to `world`: where its way
// up to the clouds' plane meets them (the plane taken at its height above
// the camera, the ground's own height small beside it).
float cloudLight(vec3 world)
{
	vec3 towards = u_daylight.xyz;
	vec2 at = world.xy + towards.xy * cloudRange(towards.z, 0.05, u_direct.w > 0.5);
	return 1.0 - 0.92 * cloudDensity(at);
}

// 1 where the light reaches `world`, 0 in a shadow; `normal` of its face, or
// none.
float sunlit(vec3 world, vec3 normal)
{
	if (u_shadow.x < 0.5)
	{
		return 1.0;
	}
	vec3 n = dot(normal, normal) > 0.0001 ? normalize(normal) : vec3_splat(0.0);
	vec3 towards = u_daylight.xyz;
	// Half a texel out the four lookups of the coarser squares join without
	// the plateau. At their distance a finer ramp would not show.
	bool modernRamp = u_direct.w > 0.5;
	float d = modernRamp ? 0.5 * u_shadow.y : u_shadow.y;
	vec3 lift = (n + towards) * 1.5;
	float lit = 0.0;
	float left = 1.0; // the share of the answer still to be found
	vec3 across, up, acrossShare, upShare;
	vec4 at = mul(frameShadowMtx(0), vec4(world + lift * u_shadowTexel.x, 1.0));
	float share = squareShare(at);
	if (share > 0.0)
	{
		if (modernRamp)
		{
			shadowAxis(at.x / u_shadow.y, across, acrossShare);
			shadowAxis(at.y / u_shadow.y, up, upShare);
			across *= u_shadow.y;
			up *= u_shadow.y;
			lit = share * SHADOW_TENT(s_shadow0, at, across, up, acrossShare, upShare);
		}
		else
		{
			lit = share * SHADOW_TAPS(s_shadow0, at, d);
		}
		left = 1.0 - share;
	}
	if (left > 0.0)
	{
		at = mul(frameShadowMtx(1), vec4(world + lift * u_shadowTexel.y, 1.0));
		share = squareShare(at);
		if (share > 0.0)
		{
			lit += left * share * SHADOW_TAPS(s_shadow1, at, d);
			left *= 1.0 - share;
		}
	}
	if (left > 0.0)
	{
		at = mul(frameShadowMtx(2), vec4(world + lift * u_shadowTexel.z, 1.0));
		share = squareShare(at);
		if (share > 0.0)
		{
			lit += left * share * SHADOW_TAPS(s_shadow2, at, d);
			left *= 1.0 - share;
		}
	}
	if (left > 0.0)
	{
		at = mul(frameShadowMtx(3), vec4(world + lift * u_shadowTexel.w, 1.0));
		share = squareShare(at);
		if (share > 0.0)
		{
			lit += left * share * SHADOW_TAPS(s_shadow3, at, d);
			left *= 1.0 - share;
		}
	}
	// Past the last square nothing is known to stand in the light.
	return lit + left;
}

// How much of a room's beams would come by its side windows on the way to
// `world`. It must have come by a row of panes (124 to 258 up), or it would
// shine in at every seam of the walls, and without the depth map it would
// shine through them.
float sideBeam(vec3 world)
{
	vec3 towards = ROOM_BEAM_WAY.xyz;
	if (u_shadow.x < 0.5 || abs(towards.x) < 0.02)
	{
		return 0.0;
	}
	float wall = towards.x > 0.0 ? ROOM_BEAM_WAY.w : -ROOM_BEAM_WAY.w;
	vec3 entry = world + towards * ((wall - world.x) / towards.x);
	float off = min(abs(entry.z - 191.0), abs(entry.z - 191.0 - ROOM_BEAM.w));
	return (1.0 - smoothstep(70.0, 78.0, off)) * step(20.0, entry.y) * step(entry.y, u_ambient.x - 20.0);
}

// What the frames, the walls and the furniture leave of a beam at `world` on
// a face `face`. The round window is an opening in the depth map, too.
float beamSeen(vec3 world, vec3 face)
{
	if (u_shadow.x < 0.5)
	{
		return 1.0;
	}
	vec3 lift = (normalize(face) + ROOM_BEAM_WAY.xyz) * (1.5 * u_shadowTexel.x);
	vec4 at = mul(frameShadowMtx(0), vec4(world + lift, 1.0));
	vec3 across, up, acrossShare, upShare;
	shadowAxis(at.x / u_shadow.y, across, acrossShare);
	shadowAxis(at.y / u_shadow.y, up, upShare);
	across *= u_shadow.y;
	up *= u_shadow.y;
	return SHADOW_TENT(s_shadow0, at, across, up, acrossShare, upShare);
}

// What the round window lets through at `p`, in units of its radius: the
// panes of roseGlass (assets/entryway.cpp), linear. Its leads are lost in the
// width of the beam.
vec3 roseTint(vec2 p)
{
	float r = length(p);
	// The cosines of four and twelve times the bearing, by powers of it.
	vec2 once = p / max(r, 0.001);
	vec2 twice = vec2(once.x * once.x - once.y * once.y, 2.0 * once.x * once.y);
	vec2 four = vec2(twice.x * twice.x - twice.y * twice.y, 2.0 * twice.x * twice.y);
	vec2 eight = vec2(four.x * four.x - four.y * four.y, 2.0 * four.x * four.y);
	float twelve = eight.x * four.x - eight.y * four.y;
	vec3 gold = vec3(0.94, 0.53, 0.12);
	vec3 lancet = mix(vec3(0.05, 0.42, 0.46), vec3(0.58, 0.08, 0.04), smoothstep(0.1, 0.6, four.x));
	float petal = smoothstep(-0.1, 0.4, twelve) * smoothstep(0.19, 0.25, r) * (1.0 - smoothstep(0.76, 0.84, r));
	vec3 glass = mix(vec3(0.03, 0.12, 0.25), lancet, petal);
	glass = mix(gold, glass, smoothstep(0.13, 0.20, r));
	glass = mix(glass, gold, smoothstep(0.88, 0.92, r));
	return glass * (1.0 - smoothstep(0.94, 1.0, r));
}

vec3 roseBeam(vec3 world)
{
	vec3 towards = ROOM_BEAM_WAY.xyz;
	float run = ROOM_ROSE.x - world.y;
	// Only on the floor it stands over.
	if (ROOM_ROSE.z <= 0.0 || run * towards.y <= 0.0 || world.z < ROOM_ROSE.y - 369.0)
	{
		return vec3_splat(0.0);
	}
	vec3 entry = world + towards * (run / towards.y);
	return roseTint((entry.xz - vec2(0.0, ROOM_ROSE.y)) / ROOM_ROSE.z);
}

// The sun or the moon on the floor and the furniture of a room.
vec3 roomBeam(vec3 world, vec3 face, vec3 n, Brdf m, vec3 strand)
{
	vec3 towards = ROOM_BEAM_WAY.xyz;
	if (ROOM_BEAM_WAY.w <= 0.0 || dot(face, towards) <= 0.0 || world.y > u_ambient.x - 2.0)
	{
		return vec3_splat(0.0);
	}
	vec3 arriving = vec3_splat(sideBeam(world)) + roseBeam(world);
	if (dot(arriving, vec3_splat(1.0)) <= 0.0)
	{
		return arriving;
	}
	arriving *= beamSeen(world, face);
	return ROOM_BEAM.rgb * arriving * directResponse(m, n, towards, max(dot(n, towards), 0.0), strand);
}

// Where over s_shore the point `at` of the terrain lies.
vec2 shoreAcross(vec2 at)
{
	return vec2(at.x + u_shore.z, u_shore.z - at.y) / (2.0 * u_shore.z);
}

// The waves washing onto the shore at `edge` map units from the water's edge
// (seaward above 0, inland below), `seconds` on, at the point `at`: x how much
// foam, y how much the wash covers it. The wash runs up the land and back
// every few seconds, not all along the shore at once; its front is ragged and
// soft, the foam solid behind it and lacy farther out.
vec2 shoreWash(float edge, vec2 at, float seconds)
{
	float swell = 0.5 + 0.5 * sin(seconds * 1.25 + 6.2831853 * fbm(at / 700.0));
	float front = mix(-110.0, 10.0, swell);
	float d = edge + (fbm(at / 45.0 + vec2(seconds * 0.03, 0.0)) - 0.5) * 60.0;
	float covered = smoothstep(front - 25.0, front + 15.0, d);
	float width = 90.0 + 60.0 * (1.0 - swell);
	float lace = smoothstep(0.35, 0.6, fbm(at / 60.0 + vec2(seconds * 0.05, seconds * -0.04)));
	float rim = 1.0 - smoothstep(front + width * 0.4, front + width, d);
	float solid = 1.0 - smoothstep(front, front + width * 0.45, d);
	return vec2(covered * clamp(max(rim * lace, solid * 0.85), 0.0, 0.85), covered);
}

// Worn, uneven stones. The two closest centres give a rim which stays
// continuous across cells. Vary both the colour and height of each stone.
vec3 aggregate(vec2 position)
{
	vec2 base = floor(position);
	vec2 within = position - base;
	vec2 nearest = vec2_splat(8.0);
	float tint = 0.0;
	for (int j = -1; j <= 1; ++j)
	{
		for (int i = -1; i <= 1; ++i)
		{
			vec2 at = vec2(float(i), float(j));
			vec2 cell = base + at;
			vec2 offset = vec2(hash3(vec3(cell, 8.9)), hash3(vec3(cell, 4.1)));
			vec2 delta = at + 0.16 + 0.68 * offset - within;
			float d = dot(delta, delta);
			if (d < nearest.x)
			{
				tint = offset.x * 0.72 + offset.y * 0.28;
			}
			nearest = vec2(min(nearest.x, d), min(nearest.y, max(nearest.x, d)));
		}
	}
	vec2 radius = sqrt(nearest);
	float gap = radius.y - radius.x;
	return vec3(smoothstep(0.03, 0.195, gap), smoothstep(0.04, 0.42, gap), tint);
}

// Perturb the normal in the tangent plane from the height field's screen
// derivatives. This also works on mirrored UVs, terrain and moving doors.
vec3 relief(vec3 normal, vec3 dx, vec3 dy, vec2 dh)
{
	vec3 a = cross(dy, normal);
	vec3 b = cross(normal, dx);
	float area = dot(dx, a);
	vec3 gradient = (a * dh.x + b * dh.y) * sign(area) / max(abs(area), 0.0001);
	return normalize(normal - gradient / max(1.0, length(gradient) * 1.25));
}

// Recover the two UV gradients in the plane of the face. Keep the sign of
// each independently for mirrored islands. Dividing by the signed screen
// area reduces to its sign after normalising each axis. Degenerate mappings
// and edge-on triangles retain the mesh normal.
vec3 mappedNormal(vec3 n, vec3 dx, vec3 dy, vec2 du, vec2 dv, vec2 xy)
{
	vec3 a = cross(dy, n);
	vec3 b = cross(n, dx);
	float area = dot(dx, a);
	float determinantUV = du.x * dv.y - du.y * dv.x;
	if (area * area <= 1e-10 * dot(dx, dx) * dot(dy, dy) ||
	    determinantUV * determinantUV <= 1e-10 * dot(du, du) * dot(dv, dv))
	{
		return n;
	}
	vec3 t = a * du.x + b * dv.x;
	vec3 bitangent = a * du.y + b * dv.y;
	t *= sign(area) * inversesqrt(max(dot(t, t), 1e-20));
	bitangent *= sign(area) * inversesqrt(max(dot(bitangent, bitangent), 1e-20));
	float z = sqrt(max(1.0 - dot(xy, xy), 0.001));
	return normalize(n * z + t * xy.x + bitangent * xy.y);
}

// The slopes in the original height field can rise several cells over
// a single tile. Lay stone across them in world space. Both side views
// share the same dipping strata. Their derivatives are computed before
// the varying coverage test, including at grazing angles.
vec3 strata(vec3 p)
{
	return vec3(p.x, p.y, -p.z + 0.12 * p.x - 0.18 * p.y) / vec3(1120.0, 1120.0, 830.0);
}

// The mirror sampler on dry ground carries slope, roughness and value.
// Project the slopes into a common frame before forming a world normal.
void rockPlane(vec2 at, vec2 dx, vec2 dy, float share, inout float value, inout float rough, out vec2 slope)
{
	vec4 map = gradLookup(s_reflection, at, dx, dy);
	value += share * map.a;
	rough += share * map.b;
	slope = share * (map.rg * 255.0 - 128.0) / 127.0;
}

void main()
{
	// Smoothed, the texture is taken from no farther than the face's own
	// range of it: no line of its other edge, nor of a part of it past the
	// face, where the face ends. The coordinates are kept inside the range by
	// the reach of the pixel's filtering there, from their slopes (the mip
	// level and the slant: half the pixel's footprint, half a texel at the
	// least); and
	// along an axis over which the face lies within one copy of the texture,
	// that copy is held at its edges by the sampler too; a face over more
	// than one copy along an axis repeats it there (assets::heldAxes,
	// assets::findTextureSeams). The sampler is picked by the face, the
	// slopes taken before it.
	vec2 uv = v_texcoord0;
	vec2 slopeX = dFdx(uv);
	vec2 slopeY = dFdy(uv);
	// Still water (indoors, u_water.x 3): its sway and the rings of drops
	// bend what is seen through it, some texels at most (still_water.sh).
#if MM6R_WAVES || MM6R_FOUNTAIN
	bool stillFace = false;
#else
	bool stillFace = u_water.x > 2.5;
#endif
	vec3 still = vec3_splat(0.0);
	if (stillFace)
	{
		still = stillWater(v_world.xy, u_water.y, u_direct.w > 0.5);
		uv += still.xy * 8.0 / vec2(textureSize(s_texture, 0));
	}
	vec2 materialUV = uv;
	vec2 normalWeight = vec2_splat(1.0);
	// Only the Modern paving draw has a repeating swatch above the local
	// gravel. Keep the original held UVs and derivatives for that gravel.
#if MM6R_WAVES || MM6R_FOUNTAIN
	bool setts = false;
#else
	bool setts = u_uvOffset.w == 5.0 && u_ambient.w > 0.5 && u_direct.w > 0.5;
#endif
	vec2 bed = uv;
	vec2 bedX = slopeX;
	vec2 bedY = slopeY;
	if (setts)
	{
		bed = pavingCourses(v_world.xy);
		bedX = dFdx(bed);
		bedY = dFdy(bed);
	}
	vec4 color;
	if (v_range.x <= v_range.z)
	{
		vec2 reach = 0.5 * max(max(abs(slopeX), abs(slopeY)), 1.0 / vec2(textureSize(s_texture, 0)));
		vec2 least = min(v_range.xy + reach, (v_range.xy + v_range.zw) * 0.5);
		vec2 most = max(v_range.zw - reach, least);
		vec2 kept = clamp(uv, least, most);
		const float slack = 0.001;
		vec2 copy = floor(v_range.xy + slack);
		bool holdU = v_range.z <= copy.x + 1.0 + slack;
		bool holdV = v_range.w <= copy.y + 1.0 + slack;
		vec2 within = vec2(holdU ? clamp(kept.x - copy.x, 0.0, 1.0) : kept.x,
		                   holdV ? clamp(kept.y - copy.y, 0.0, 1.0) : kept.y);
		materialUV = within;
		if (u_uvOffset.w > 1.5 && u_uvOffset.w < 6.5 && (holdU || holdV))
		{
			// The material sampler repeats and its generated slopes use
			// neighbours across the seam. On each held axis, stay inside
			// the outer texel centres and fade out that slope at the edge.
			vec2 size = vec2(textureSize(s_material, 0));
			vec2 inset = 0.5 / size;
			vec2 edge = min(uv - copy, 1.0 - (uv - copy)) * size;
			vec2 weight = smoothstep(vec2_splat(0.5), vec2_splat(1.5), edge);
			if (holdU)
			{
				materialUV.x = clamp(within.x, inset.x, 1.0 - inset.x);
				normalWeight.x = weight.x;
			}
			if (holdV)
			{
				materialUV.y = clamp(within.y, inset.y, 1.0 - inset.y);
				normalWeight.y = weight.y;
			}
		}
		if (setts)
		{
			holdU = false;
			holdV = false;
			kept = bed;
		}
		if (holdU && holdV)
		{
			color = gradLookup(s_textureHeld, within, slopeX, slopeY);
		}
		else if (holdU)
		{
			color = gradLookup(s_textureHeldU, within, slopeX, slopeY);
		}
		else if (holdV)
		{
			color = gradLookup(s_textureHeldV, within, slopeX, slopeY);
		}
		else
		{
			color = gradLookup(s_texture, kept, bedX, bedY);
		}
	}
	else
	{
		color = gradLookup(s_texture, bed, bedX, bedY);
	}
	// A fountain's falling water, marked in its picture (u_water.x 2;
	// water_sprites.h): drawn as water at the end.
	vec3 painted = color.rgb;
#if MM6R_FOUNTAIN
	float falling = clamp((0.95 - color.a) / 0.15, 0.0, 1.0);
#else
	float falling = 0.0;
#endif
#if MM6R_WAVES
	bool waterFace = true;
#else
	bool waterFace = false;
#endif
	// A pixel's sides on the face in map units (for the water's waves),
	// taken before any branch.
	vec3 dx = dFdx(v_world);
	vec3 dy = dFdy(v_world);
	vec2 sideX = dx.xy;
	vec2 sideY = dy.xy;
	bool modern = u_direct.w > 0.5;
	bool ground = u_ambient.w > 0.5;
#if MM6R_WAVES || MM6R_FOUNTAIN
	bool physical = false;
#else
	bool physical = modern && u_lighting.y > 0.5 && u_water.x < 0.5;
#endif
	bool surface = physical && u_uvOffset.w > -0.5;
#if MM6R_WAVES || MM6R_FOUNTAIN
	bool skinnedMesh = false;
	bool blades = false;
	bool canopy = false;
#else
	bool skinnedMesh = u_uvOffset.w < -0.5 && u_uvOffset.w > -0.875;
	// Grass of any ring (foliage.sh), not the stones of a ground patch.
	bool blades = physical && u_uvOffset.w < -1.5 && (v_texcoord0.x < 0.5 || u_uvOffset.w < -2.4);
	bool canopy = physical && u_uvOffset.w < -1.2 && u_uvOffset.w > -1.4;
#endif
	// The share of the open sky a blade or a leaf sees past its neighbours:
	// little at the root and inside the crown, all of it at the tips.
	float openness = canopy ? clamp(v_range.w, 0.0, 1.0) : 1.0;
	vec3 normal = dot(v_face.xyz, v_face.xyz) > 0.0001 ? normalize(v_face.xyz) : vec3(0.0, 0.0, 1.0);
	vec3 detailNormal = normal;
	float roughness = skinnedMesh ? v_range.z : 0.76;
	float metalness = skinnedMesh ? v_range.w : 0.0;
	float pane = 0.0;
	bool overlight = false;
	float height = 0.0;
	float grass = 0.0;
	float bank = 0.0;
	vec3 grainSlope = vec3_splat(0.0);
	float footprint = max(length(dx), length(dy));
	float closeUp = 1.0 - smoothstep(2.0, 12.0, footprint);
	if (surface)
	{
		// Dominant-axis coordinates keep the same detail across adjoining
		// tiles. Irregular patches of grass, grit and flecks of worn rock.
		vec3 axis = abs(normal);
		bool flatFace = ground || axis.z > max(axis.x, axis.y);
		vec2 pos = flatFace ? v_world.xy : (axis.x > axis.y ? v_world.yz : v_world.xz);
		vec2 du = flatFace ? dx.xy : (axis.x > axis.y ? dx.yz : dx.xz);
		vec2 dv = flatFace ? dy.xy : (axis.x > axis.y ? dy.yz : dy.xz);
		vec4 coarse = gradLookup(s_detail, pos / 1750.0, du / 1750.0, dv / 1750.0) * 2.0 - 1.0;
		vec4 fine = gradLookup(s_detail, pos / 270.0, du / 270.0, dv / 270.0) * 2.0 - 1.0;
		float value = dot(color.rgb, vec3(0.27, 0.61, 0.12));
		float wet = u_clouds.z * smoothstep(0.4, 0.95, normal.z);
		float street = u_uvOffset.w > 2.5 ? 1.0 : 0.0;
		float polish = 0.0;
		bool mapped = u_uvOffset.w > 1.5 && u_uvOffset.w < 6.5;
		if (mapped)
		{
			vec4 finish = gradLookup(s_material, setts ? bed : materialUV, bedX, bedY);
			if (setts)
			{
				// Foot traffic polishes the high faces, leaving the joints rough.
				polish = smoothstep(0.22, 0.53, value) * (0.64 + 0.32 * coarse.a);
				color.rgb = pavingTint(color.rgb, bed, coarse.a, fine.a, value, footprint);
				value = dot(color.rgb, vec3(0.27, 0.61, 0.12));
				finish.b -= 0.12 * polish;
				vec2 stone = (finish.rg * 255.0 - 128.0) / 127.0;
				detailNormal = mappedNormal(normal, dx, dy, bedX, bedY, stone * (1.0 - 0.26 * polish));
			}
			if (ground && u_uvOffset.w > 4.5)
			{
				// Match both colour and relief to the neighbouring gravel.
				// A mixed terrain tile carries its own coverage in alpha.
				float grit;
				if (u_uvOffset.w > 5.5)
				{
					grit = max((finish.a * 255.0 - 1.0) / 254.0, 0.0);
					// Where both corners touch dirt the full edge must meet
					// it, even on a tile painted for a different junction.
					vec2 rim = min(v_texcoord0, 1.0 - v_texcoord0);
					float edge = 1.0 - smoothstep(0.004, 0.066 + 0.026 * fine.b, min(rim.x, rim.y));
					grit = max(grit, edge * smoothstep(0.89, 0.995, -v_shade.y));
					finish.a = 1.0 / 255.0;
					street = grit;
				}
				else
				{
					grit = pavingWear(v_shade.y, v_texcoord0, coarse.a, fine.a, value);
				}
				if (grit > 0.001)
				{
					color.rgb = mix(color.rgb, gradLookup(s_textureHeldU, materialUV, slopeX, slopeY).rgb, grit);
					vec4 gravel = gradLookup(s_textureHeldV, materialUV, slopeX, slopeY);
					if (setts)
					{
						// The two tangent frames differ. Blend in world space.
						vec2 soil = (gravel.rg * 255.0 - 128.0) / 127.0;
						vec3 earth = mappedNormal(normal, dx, dy, slopeX, slopeY, soil * normalWeight);
						detailNormal = normalize(mix(detailNormal, earth, grit));
						polish *= 1.0 - grit;
					}
					finish = mix(finish, gravel, grit);
					value = dot(color.rgb, vec3(0.27, 0.61, 0.12));
				}
			}
			if (!setts)
			{
				vec2 xy = (finish.rg * 255.0 - 128.0) / 127.0;
				detailNormal = mappedNormal(normal, dx, dy, slopeX, slopeY, xy * normalWeight);
			}
			roughness = finish.b;
			metalness = finish.a;
			// Windows and the lights over the doors keep their share of
			// clear glass in the lane of the metal.
			overlight = u_uvOffset.w == 2.125 || u_uvOffset.w == 2.25;
			if (overlight || (u_uvOffset.w > 3.5 && u_uvOffset.w < 4.5))
			{
				pane = max((finish.a * 255.0 - 1.0) / 254.0, 0.0);
				metalness = 0.0;
			}
			// The entrance swatch paints dark, nearly neutral iron over
			// warmer boards. Keep the grain and pick up the iron's sheen.
			if (u_uvOffset.w == 2.125)
			{
				float oak = smoothstep(0.024, 0.105, color.r - color.b);
				color.rgb *= mix(vec3(0.83, 0.87, 0.91), vec3(1.26, 1.19, 1.11), oak);
				roughness = mix(0.47, roughness, max(oak, pane));
				metalness = 0.58 * (1.0 - oak) * (1.0 - pane);
			}
			else if (u_uvOffset.w == 2.375)
			{
				color.rgb *= vec3(1.29, 1.24, 1.16);
			}
		}
		vec2 slopes = fine.rg * 0.42 + coarse.rg * 0.18;
		grainSlope = flatFace ? vec3(slopes, 0.0) : (axis.x > axis.y ? vec3(0.0, slopes) : vec3(slopes.x, 0.0, slopes.y));
		if (ground)
		{
			float green = smoothstep(0.0, 0.082, color.g - max(color.r, color.b));
			grass = green * (1.0 - street);
			float path = smoothstep(0.035, 0.126, color.r - color.g) * smoothstep(0.02, 0.14, color.r - color.b);
			// Pavers or a laid gravel surface supply their own grain.
			path *= 1.0 - street;
			path *= smoothstep(0.76, 0.98, normal.z);
			vec3 earth = mix(color.rgb, value * vec3(1.13, 1.015, 0.88), 0.59 * path);
			vec3 meadow = mix(color.rgb, value * vec3(0.79, 1.11, 0.48), 0.52);
			meadow *= mix(vec3(0.68, 0.84, 0.81), vec3(1.19, 1.11, 0.88), smoothstep(-0.64, 0.57, coarse.a + fine.a * 0.42));
			color.rgb = mix(earth, meadow, grass);
			// The material map already contains the albedo's relief.
			height = mapped ? 0.0 : value * 2.4;
			if (path * closeUp > 0.001)
			{
				vec2 paving = vec2(pos.x + 0.18 * pos.y, pos.y - 0.18 * pos.x) / vec2(60.0, 42.0);
				vec3 stone = aggregate(paving + 0.052 * fine.a + 0.12 * coarse.a);
				float worn = 0.91 - 0.28 * smoothstep(0.02, 0.62, coarse.a);
				float amount = path * worn * closeUp;
				vec3 tint = mix(vec3(0.76, 0.69, 0.62), vec3(1.07, 1.08, 1.06), stone.z);
				vec3 rock = mix(color.rgb * 0.50, (color.rgb * 0.43 + vec3(0.31, 0.278, 0.238)) * tint, stone.x);
				color.rgb = mix(color.rgb, rock, amount);
				height += amount * (stone.x * 2.6 + stone.y * 1.8 + stone.z * stone.x);
			}
			color.rgb *= 1.0 + fine.b * (0.29 - 0.17 * polish) + coarse.b * 0.17 + coarse.a * 0.095;
			// Past the last blades the same gusts still cross the meadow: a
			// bent sward shows its paler backs (see the blades below).
			if (grass > 0.001)
			{
				color.rgb *= 1.0 + grass * 0.17 * (windGust(v_world.xy, u_water.y) - 0.5) * min(length(u_water.zw), 1.0);
				// Between the stems about the eye lie last year's stalks in
				// the shade of the sward. It thins out with the distance
				// (ground_cover.cpp) until only its tips are seen.
				float under = grass * (1.0 - smoothstep(240.0, 980.0, distance(v_world, u_eye.xyz)));
				if (under > 0.001)
				{
					vec2 comb = vec2(0.0156, 0.0053);
					vec2 stalk = vec2(pos.x + 0.41 * pos.y, pos.y - 0.41 * pos.x) * comb;
					vec2 stalkX = vec2(du.x + 0.41 * du.y, du.y - 0.41 * du.x) * comb;
					vec2 stalkY = vec2(dv.x + 0.41 * dv.y, dv.y - 0.41 * dv.x) * comb;
					vec4 litter = gradLookup(s_detail, stalk, stalkX, stalkY) * 2.0 - 1.0;
					vec3 thatch = vec3(0.80, 0.74, 0.64) * (1.0 + 0.46 * litter.b + 0.16 * litter.a);
					color.rgb *= mix(vec3_splat(1.0), thatch, under);
				}
			}
			grainSlope *= 1.0 - 0.42 * polish;
			roughness = (mapped ? roughness : 0.88) - 0.16 * path - 0.29 * wet;
			// Rain collects between stones and in shallow ruts. Filled
			// hollows reflect a tighter, smoother patch of sky.
			float film = street * wet * smoothstep(-0.22, 0.49, coarse.a - 0.42 * fine.b + 0.38 - value);
			roughness = mix(roughness, 0.25, film);
			detailNormal = mix(detailNormal, normal, 0.42 * film);
			grainSlope *= 1.0 - 0.65 * film;
			if (!setts && u_reflect.x < -0.5 && v_face.w < 0.0)
			{
				// Negative outdoor sector carries an incline averaged
				// across all cells meeting at each corner. Break the soil
				// line up with the same field as the neighbouring grass.
				bank = smoothstep(0.04, 0.47, -v_face.w);
				if (bank > 0.001)
				{
					vec3 p = strata(v_world);
					vec3 sx = strata(dx);
					vec3 sy = strata(dy);
					// Bedding bends at a larger scale than the visible cracks.
					// Sample across the height as well as the ground, so even
					// an almost vertical escarpment gets varied soil cover.
					vec2 across = vec2(0.54, -0.43);
					vec4 fold = gradLookup(s_detail, vec2(dot(p.xy, across), p.z * 0.54),
					                       vec2(dot(sx.xy, across), sx.z * 0.54),
					                       vec2(dot(sy.xy, across), sy.z * 0.54)) * 2.0 - 1.0;
					p.z += 0.075 * fold.a + 0.026 * coarse.a;
					p.xy += vec2(0.038, -0.056) * fold.a;
					vec3 weights = max(axis, vec3_splat(-0.32 * v_face.w));
					weights.z *= 0.78 + 0.51 * v_face.w;
					weights *= weights;
					weights *= weights;
					weights /= dot(weights, vec3_splat(1.0));
					float stoneValue = 0.0;
					float rough = 0.0;
					vec2 a, b, c;
					rockPlane(p.yz, sx.yz, sy.yz, weights.x, stoneValue, rough, a);
					rockPlane(p.xz, sx.xz, sy.xz, weights.y, stoneValue, rough, b);
					rockPlane(p.xy, sx.xy, sy.xy, weights.z, stoneValue, rough, c);
					vec3 slope = vec3(b.x + c.x, a.x + c.y, -a.y - b.y);
					vec3 rock = normalize(normal + 1.3 * (slope - normal * dot(slope, normal)));
					// Take the palette from a broad mip, not the stretched
					// vertical grain of a flat grass, gravel or snow tile.
					vec3 soil = texture2DLod(s_textureHeld, materialUV, 4.5).rgb;
					float moss = smoothstep(0.01, 0.085, soil.g - max(soil.r, soil.b));
					float frost = smoothstep(0.52, 0.80, soil.b) * smoothstep(0.40, 0.66, soil.g);
					float up = smoothstep(0.25, 0.91, normal.z);
					// On a cliff the projected ground detail stretches into vertical
					// stripes. Carry the cracks of the underlying stone into the sod.
					float strataGrain = mix(stoneValue - 0.465, fine.a, up);
					float ridge = -v_face.w + 0.22 * (0.57 - up) + 0.42 * fold.a + 0.24 * coarse.a + 0.23 * strataGrain;
					float exposure = smoothstep(0.28, 0.81, ridge - frost * up * 0.45);
					vec3 tint = mix(soil, vec3_splat(0.38), 0.75 * moss + 0.40 * frost);
					float shade = max(0.055, (stoneValue - 0.465) * 1.53 + 0.41);
					vec3 stone = shade * clamp(0.36 + 1.35 * tint, vec3_splat(0.51), vec3_splat(1.16));
					stone *= 0.94 + 0.21 * fold.b + 0.16 * fold.a;
					stone *= 1.0 - u_clouds.z * 0.17 * (1.0 - smoothstep(0.18, 0.52, stone.g));
					vec3 cover = soil * (0.99 + 0.20 * fold.b + 0.13 * coarse.a + 0.17 * mix(stoneValue - 0.465, fine.b, up));
					cover *= mix(vec3_splat(1.0), vec3(0.88, 1.07, 0.65), moss);
					color.rgb = mix(color.rgb, mix(cover, stone, exposure), bank);
					roughness = mix(roughness, mix(0.86, rough, exposure) - 0.23 * u_clouds.z, bank);
					detailNormal = mix(detailNormal, mix(normal, rock, 0.2 + 0.8 * exposure), bank);
					grass *= 1.0 - bank * exposure;
					grainSlope *= 1.0 - 0.85 * bank;
					height *= 1.0 - bank;
				}
			}
		}
		else
		{
			// An atlas painted for a coin or a pane has no height channel.
			// Wall-scale relief would be thicker than the entire coin.
			height = mapped || u_uvOffset.w > 6.5 ? 0.0 : smoothstep(0.08, 0.68, value) * 2.7;
			color.rgb *= 1.0 + fine.b * 0.18 + coarse.b * 0.085 + fine.a * 0.055;
			roughness = (mapped ? roughness : 0.81 - 0.28 * value) + fine.a * 0.065 - wet * 0.24;
			// Buildings in the open have stood through many winters. The
			// carriage is newer and keeps its lantern's spill in v_shade.
			if (u_daylight.w > 0.5 && u_lighting.w >= 0.0 && u_uvOffset.w != 2.75)
			{
				if (axis.z < 0.28)
				{
					vec2 run = vec2(1.0 / 118.0, 1.0 / 1500.0);
					float streak = gradLookup(s_detail, pos * run, du * run, dv * run).a * 2.0 - 1.0;
					openness *= weatherWall(soilClearance(v_shade.y), coarse, fine, streak * (1.0 - pane),
					                        u_clouds.z, color.rgb, roughness);
				}
				else if (normal.z > 0.0)
				{
					weatherRoof(normal.z, coarse, fine, color.rgb, roughness);
				}
			}
		}
	}
	vec2 dh = vec2(dFdx(height), dFdy(height));
	if (surface)
	{
		vec3 grain = grainSlope - normal * dot(normal, grainSlope);
		vec3 bumped = detailNormal + (relief(normal, dx, dy, dh * closeUp) - normal) + grain * closeUp;
		if (ground)
		{
			// A grazing pixel spans several blades along the view. Average
			// their slopes before the low sun picks out individual glints.
			vec3 eye = u_eye.xyz - v_world;
			float cosine = abs(dot(normal, eye)) / max(length(eye), 0.001);
			float grazing = 1.0 - smoothstep(0.11, 0.25, cosine);
			float unresolved = smoothstep(2.5, 7.0, footprint);
			bumped = mix(bumped, normal, 0.85 * grass * grazing * unresolved);
		}
		detailNormal = normalize(bumped);
	}
	if (blades)
	{
		// The broad swaths of the meadow tint its blades as they do the
		// soil, so no ring of grass stands out round the eye.
		float tip = clamp(1.5 - 2.0 * v_texcoord0.y, 0.0, 1.0);
		vec4 coarse = gradLookup(s_detail, v_world.xy / 1750.0, sideX / 1750.0, sideY / 1750.0) * 2.0 - 1.0;
		vec4 fine = gradLookup(s_detail, v_world.xy / 270.0, sideX / 270.0, sideY / 270.0) * 2.0 - 1.0;
		float dry = smoothstep(-0.64, 0.57, coarse.a + fine.a * 0.42);
		color.rgb *= mix(vec3(0.72, 0.86, 0.84), vec3(1.15, 1.08, 0.87), dry);
		color.rgb *= 1.0 + fine.b * 0.12 + coarse.b * 0.17 + coarse.a * 0.095;
		color.rgb *= 1.0 + 0.17 * tip * (windGust(v_world.xy, u_water.y) - 0.5) * min(length(u_water.zw), 1.0);
		// Little light finds its way down between the stems. From afar a
		// clump is seen from above, its dark foot hidden by the next one.
		float away = distance(v_world, u_eye.xyz);
		float foot = mix(0.34, 0.72, smoothstep(500.0, 2400.0, away));
		openness = mix(foot, 1.0, smoothstep(0.0, 0.85, tip));
		roughness = 0.60 - 0.18 * u_clouds.z;
	}
	if (surface && u_uvOffset.w > 6.5 && u_uvOffset.w < 7.5)
	{
		clueSurface(v_world, v_range, u_water.y, color.rgb, detailNormal, roughness, metalness);
	}
	// A carved fountain shares the roughness and metalness lanes. Only
	// vs_skin marks the separate finishes with x = 2 (ActorMaterial).
	bool fitted = skinnedMesh && v_range.x > 1.5;
	bool cornea = fitted && v_range.y > 1.5;
	bool complexion = fitted && v_range.y > 0.5 && !cornea;
	if (physical && complexion)
	{
		// Attach the relief to the rest UVs. At portrait range the normal
		// breaks up highlights without painting dirt into the skin colour.
		float texels = 512.0 * max(length(slopeX), length(slopeY));
		float resolved = 1.0 - smoothstep(0.72, 2.4, texels);
		if (resolved > 0.0)
		{
			vec4 pores = gradLookup(s_detail, 3.0 * uv, 3.0 * slopeX, 3.0 * slopeY) * 2.0 - 1.0;
			detailNormal = mappedNormal(normal, dx, dy, slopeX, slopeY, pores.xy * (0.072 * resolved));
			roughness += resolved * (0.072 * pores.a + 0.048 * pores.b);
		}
	}
	bool hair = fitted && v_range.y < -0.5;
	if (physical && hair)
	{
		// Fibres finer than the atlas split the highlight along each lock.
		// Stretch the shared field along V, which follows the comb stroke.
		roughness *= 0.82;
		float texels = 512.0 * max(length(slopeX), length(slopeY));
		float resolved = 1.0 - smoothstep(0.8, 2.8, texels);
		if (resolved > 0.0)
		{
			vec2 stretch = vec2(7.0, 0.8);
			vec4 fibre = gradLookup(s_detail, stretch * uv, stretch * slopeX, stretch * slopeY) * 2.0 - 1.0;
			vec2 tilt = vec2(0.19, 0.055) * fibre.xy * resolved;
			detailNormal = mappedNormal(normal, dx, dy, slopeX, slopeY, tilt);
			roughness += 0.05 * resolved * fibre.a;
		}
	}
	bool leaves = u_uvOffset.w < -1.2 && u_uvOffset.w > -1.4 && v_texcoord0.x > 0.2 && v_texcoord0.x < 0.4;
	float viewCosine = 1.0;
	Brdf material;
	material.viewDir = vec3_splat(0.0);
	material.diffuse = vec3_splat(0.0);
	material.f0 = vec3_splat(0.0);
	material.noV = 1.0;
	material.alpha2 = 0.0;
	material.f90 = 1.0;
	vec3 strand = vec3_splat(0.0);
	if (physical)
	{
		vec3 eye = u_eye.xyz - v_world;
		material.viewDir = eye / max(length(eye), 0.001);
		// A reverse view of a two-sided spray can be face-on. Keep the
		// outward normal for the sky, sun and the shadow-map offset.
		viewCosine = dot(detailNormal, material.viewDir);
		material.noV = clamp(leaves ? abs(viewCosine) : viewCosine, 0.01, 1.0);
		vec3 albedo = linearLight(clamp(color.rgb, vec3_splat(0.0), vec3_splat(1.0)));
		material.diffuse = albedo * (1.0 - metalness);
		// Glass lets the light through to the room (windows.sh). Only the
		// dust on it still scatters some.
		material.diffuse *= u_daylight.w > 0.5 ? 1.0 - 0.80 * pane : 1.0;
		float reflectance = cornea ? 0.021 : (complexion ? 0.028 : 0.04);
		// Looking along a meadow the eye meets upright blades, never one
		// smooth sheet. Under a low sun such a sheet would shine like wet
		// sand. Rain on the blades brings back a part of it.
		float sward = blades ? 1.0 : grass;
		reflectance = mix(reflectance, 0.022, sward);
		material.f90 = mix(1.0, 0.07 + 0.22 * u_clouds.z, sward);
		material.f0 = mix(vec3_splat(reflectance), albedo, metalness);
		// Broaden highlights when the normals vary within a pixel. Compute
		// the derivatives before the alpha test or reflection clip.
		vec3 nx = dFdx(detailNormal);
		vec3 ny = dFdy(detailNormal);
		float variance = min(0.14, 0.18 * (dot(nx, nx) + dot(ny, ny)));
		roughness = clamp(roughness, 0.22, 1.0);
		float alpha = roughness * roughness;
		material.alpha2 = min(1.0, alpha * alpha + variance);
		if (hair)
		{
			// Light leaving through the back of a fibre takes up its dye.
			material.f0 += 0.07 * albedo;
			// A line of constant U follows V along a lock. Only squared
			// projections matter, so no division by the UV determinant.
			vec3 t = dy * slopeX.x - dx * slopeY.x;
			t -= detailNormal * dot(detailNormal, t);
			float length2 = dot(t, t);
			float area = slopeX.x * slopeY.y - slopeX.y * slopeY.x;
			if (area * area > 1e-8 * dot(slopeX, slopeX) * dot(slopeY, slopeY) && length2 > 1e-14)
				strand = t * inversesqrt(max(length2, 1e-14));
		}
	}
	if (color.a < 0.5)
	{
		discard;
	}
	// The cut ends of the hair are tested, never blended.
	if (hair)
	{
		color.a = 1.0;
	}
	// The mirrored world: nothing under the water.
	if (u_clip.x > 0.5 && v_world.z < u_clip.y - 1.0)
	{
		discard;
	}
	// The water: its own colour under the waves, not its texture's pattern.
	if (waterFace)
	{
		color.rgb = u_waterColour.rgb;
	}
	// Still water: its bottom seen through it, of its pool's stone where it
	// has one (laid flat by the map's units, bent by the surface), else its
	// own texture; tinted by the water and darker for the depth; lighter
	// where the surface leans toward the eye, darker away, the rings'
	// crests glinting.
	if (stillFace)
	{
		if (u_uvOffset.w > 0.5)
		{
			vec2 size = vec2(textureSize(s_material, 0));
			vec2 at = v_world.xy / size;
			color.rgb = gradLookup(s_material, at + still.xy * 6.0 / size, dFdx(at), dFdy(at)).rgb;
		}
		vec2 toEye = u_eye.xy - v_world.xy;
		float facing = dot(still.xy, toEye / max(length(toEye), 1.0));
		color.rgb *= vec3(0.58, 0.72, 0.74) * (1.0 + 1.5 * facing + still.z);
	}
	if (u_lighting.y > 0.5)
	{
		vec3 unlit = color.rgb;
		bool daylit = u_daylight.w > 0.5;
		bool windowed = physical && u_ambient.w < -0.5;
		float level = daylit ? 31.0 : (u_lighting.w >= 0.0 ? u_lighting.w : v_shade.y * clamp(v_shade.x / u_lighting.z, 0.0, 1.0));
		float strongest = 0.0;
		vec4 localResponse = vec4_splat(0.0);
		for (int i = 0; i < MAX_LIGHTS; ++i)
		{
			if (float(i) >= u_lighting.x)
			{
				break;
			}
			vec4 light = frameLight(i);
			vec4 brightness = frameBrightness(i);
			bool otherSector = v_face.w > 0.5 && brightness.y > 0.5 &&
			                   abs(v_face.w - brightness.y) > 0.5;
			// In front of the plane or on it, as the exe (0x493a90): a light
			// on a wall's plane (a torch on it) lights it; a unit of slack,
			// else the point's rounding draws stripes of light and dark.
			bool behind = dot(v_face.xyz, light.xyz - v_world) < -1.0;
			float distanceToLight = distance(v_world, light.xyz);
			if (!otherSector && (!behind || windowed) && distanceToLight < light.w)
			{
				float amount = brightness.x * (1.0 - distanceToLight / light.w);
				level = min(level, 31.0 - amount);
				if (physical && amount > 0.0)
				{
					// Keep the original maximum for brightness, but blend
					// nearby highlights independently of the light list order.
					// At half strength a light has only 1/256 of the weight.
					float strength = min(amount / 31.0, 1.0);
					strongest = max(strongest, strength);
					float weight = strength * strength;
					weight *= weight;
					weight *= weight;
					vec3 localDir = (light.xyz - v_world) / max(distanceToLight, 0.001);
					float noL = max(dot(detailNormal, localDir), 0.0);
					vec3 response = directResponse(material, detailNormal, localDir, noL, vec3_splat(0.0));
					localResponse += vec4(response, 1.0) * weight;
				}
			}
		}
		float near = clamp((31.0 - level) / 31.0, 0.0, 1.0);
		float facing = 0.0;
		float visible = 1.0;
		if (daylit)
		{
			facing = dot(v_face.xyz, v_face.xyz) > 0.0001 ? max(dot(detailNormal, u_daylight.xyz), 0.0) : 0.6;
			if (facing > 0.0 || (physical && (leaves || skinnedMesh || blades)))
			{
				visible = sunlit(v_world, v_face.xyz);
				if (u_shadow.z > 0.5)
				{
					visible *= cloudLight(v_world);
				}
			}
			if (grass > 0.001 && u_shadow.x > 0.5)
			{
				// The tufts near the eye shade the soil between them. Past
				// the last of them keep the average of that shade.
				float past = smoothstep(850.0, 1490.0, distance(v_world, u_eye.xyz));
				visible *= 1.0 - 0.13 * grass * past * (1.0 - u_shadow.w);
			}
		}
		vec4 fire = fireLight(v_world, v_face.xyz, physical ? detailNormal : v_face.xyz, 0.0, material);
		float keptLight = mix(1.0, FIRE_SHADOW_KEEPS, fire.w);
		if (physical)
		{
			// Keep a broad fill for walls with a light on their own plane.
			vec3 indirect = indirectResponse(material, detailNormal, roughness, cornea);
			vec3 radiance = indirect * (near * near);
			// A room host gets more of the light from the actual fixtures.
			// At portrait range the depth falloff alone leaves little shade.
			bool host = skinnedMesh && !daylit && u_uvOffset.z < 0.0;
			if (windowed)
			{
				vec3 fixtures = localResponse.rgb * (strongest * strongest / max(localResponse.w, 1e-8));
				radiance = roomLight(v_world, material, detailNormal, roughness, metalness,
				                     indirect, fixtures, fire.w, host, strand);
				radiance += roomBeam(v_world, v_face.xyz, detailNormal, material, strand);
				keptLight = 1.0;
			}
			else if (host)
			{
				// A hearth screened by its back wall must not cut a hard
				// contour through the face as its normals turn past the fire.
				// Its own direct light still uses the shadow map in fireLight.
				keptLight = 1.0;
				radiance *= 0.70;
			}
			if (!windowed && localResponse.w > 0.0)
			{
				vec3 direct = localResponse.rgb / localResponse.w;
				vec3 response = host ? 1.05 * direct : 0.62 * direct - 0.36 * indirect;
				radiance += response * (strongest * strongest);
			}
			float sky = detailNormal.z * 0.5 + 0.5;
			if (daylit)
			{
				vec3 fill = mix(vec3(0.83, 0.76, 0.69), vec3(0.94, 1.12, 1.32), sky);
				vec3 sunlight = linearLight(u_direct.rgb * vec3(1.24, 1.15, 1.035)) * visible;
				vec3 diffuseSky = u_ambient.rgb * fill;
				vec3 reflectedSun = vec3_splat(0.0);
				if (u_lighting.w >= 0.0)
				{
					diffuseSky = outdoorFill(normal, u_ambient.rgb, diffuseSky);
					reflectedSun = groundSunlight(detailNormal.z);
				}
				vec3 outdoor = (indirect * linearLight(diffuseSky) + material.diffuse * reflectedSun) * openness;
				vec3 sunResponse = directResponse(material, detailNormal, u_daylight.xyz, facing, strand);
				if (complexion)
				{
					// Skin reflects in two lobes. A thin film of oil adds a
					// tighter one to the broad sheen of the dry surface.
					Brdf oil = material;
					oil.alpha2 = max(0.16 * material.alpha2, 0.012);
					vec3 film = directResponse(oil, detailNormal, u_daylight.xyz, facing, strand);
					sunResponse = mix(sunResponse, film, 0.28);
				}
				// The depth map is too coarse for the lowest inch of a tuft.
				outdoor += sunlight * sunResponse * (blades ? 0.25 + 0.75 * openness : 1.0);
				// Red light travels farther beneath skin. Broaden its diffuse
				// lobe most at the terminator, normalising the integral of
				// each wrapped cosine so the lit cheek doesn't bleach out.
				if (complexion)
				{
					vec3 width = vec3(0.32, 0.135, 0.072);
					vec3 divisor = 1.0 + width;
					vec3 wrapped = max(vec3_splat(0.0), dot(normal, u_daylight.xyz) + width) / (divisor * divisor);
					outdoor += material.diffuse * sunlight * (1.0 - material.f0) * (wrapped - facing) * 0.57;
				}
				else if (skinnedMesh && !cornea)
				{
					float scatter = (1.0 - metalness) * smoothstep(0.24, 0.55, roughness);
					float wrap = max(0.0, dot(detailNormal, u_daylight.xyz) + 0.22) / 1.22;
					outdoor += material.diffuse * sunlight * vec3(0.65, 0.43, 0.28) * scatter * (wrap - facing);
				}
				// Sun through the thin leaf sprays in the second atlas tile.
				if (leaves)
				{
					// A leaf scatters most of it onward: dim from the side,
					// glowing between the eye and the sun.
					float through = max(dot(-material.viewDir, u_daylight.xyz), 0.0);
					through *= through;
					vec3 leafTint = vec3(1.0, 0.92, 0.44);
					outdoor += material.diffuse * leafTint * sunlight * (0.06 + 0.62 * through * through);
					// Diffuse sky also filters through the underside in shade.
					// Gamma 2 gives the half-depth tint directly. Add only its
					// excess over the diffuse term, bounded by peak transmission.
					float back = max(-viewCosine, 0.0);
					outdoor += (color.rgb - material.diffuse) * leafTint * linearLight(diffuseSky) * (0.34 * back * openness);
				}
				else if (blades)
				{
					// A low sun barely touches an upright blade's face, yet
					// shines through it: the meadow lights up towards the sun.
					float through = max(dot(-material.viewDir, u_daylight.xyz), 0.0);
					through *= through;
					outdoor += material.diffuse * vec3(0.90, 1.0, 0.40) * sunlight * (openness * (0.12 + 0.74 * through));
				}
				else if (grass > 0.001)
				{
					// The same light still fills the sward where its blades
					// are too small to draw. Its foot keeps some in the dark.
					float through = max(dot(-material.viewDir, u_daylight.xyz), 0.0);
					through *= through;
					outdoor += material.diffuse * vec3(0.90, 1.0, 0.40) * sunlight * (grass * (0.05 + 0.46 * through));
				}
				radiance = max(radiance, outdoor);
			}
			else if (!windowed)
			{
				float bounce = host ? 0.92 + 0.15 * sky : 0.75 + 0.37 * material.noV + 0.18 * sky;
				vec3 fill = vec3(1.10, 1.055, 0.98) * bounce;
				radiance *= linearLight(fill);
			}
			// The second repeat of the trim atlas marks only wooden jambs
			// and lintels. Let the oak catch some diffuse sky and torch
			// light at night, keeping the cold iron and recesses dark.
			bool jamb = u_uvOffset.w == 2.375 || (u_uvOffset.w == 2.5 && v_texcoord0.y > 1.0);
			bool leaf = u_uvOffset.w == 2.125 || u_uvOffset.w == 2.25;
			if ((leaf || jamb) && daylit && u_lighting.w >= 0.0 && u_sun.z < 0.0)
			{
				float night = 1.0 - smoothstep(-0.15, 0.0, u_sun.z);
				vec3 delta = u_eye.xyz - v_world;
				float approach = 1.0 - smoothstep(640.0 * 640.0, 2000.0 * 2000.0, dot(delta, delta));
				float oak = jamb ? 1.45 : smoothstep(0.018, 0.098, color.r - color.b);
				vec3 gain = vec3(1.36, 1.03, 0.63) * (oak * night * approach);
				radiance += gain * material.diffuse * (linearLight(u_ambient.rgb) + 0.24 * near * near);
				fire.rgb *= 1.0 + 0.18 * gain;
			}
			// The carriage lanterns share the hull draw. Only their panes
			// emit light. The fittings reflect the precomputed local spill.
			if (u_uvOffset.w == 2.75 && daylit && v_shade.y != 0.0 && u_sun.z < 0.06)
			{
				float dusk = 1.0 - smoothstep(-0.13, 0.06, u_sun.z);
				if (v_shade.y < 0.0)
				{
					radiance += linearLight(color.rgb) * vec3(0.73, 0.57, 0.32) * dusk;
				}
				else
				{
					radiance += material.diffuse * vec3(1.0, 0.46, 0.15) * (dusk * v_shade.y);
				}
			}
			if (daylit && pane > 0.0 && u_lighting.w >= 0.0)
			{
				radiance += windowLight(pane, overlight, materialUV, v_world, normal, material.viewDir, dx, dy,
				                        slopeX, slopeY, footprint);
			}
			color.rgb = sqrt(max(radiance * (keptLight * keptLight) + fire.rgb, vec3_splat(0.0)));
		}
		else
		{
			vec3 light = u_ambient.rgb + u_direct.rgb * (facing * visible);
			color.rgb *= daylit ? max(light, vec3_splat(near)) : vec3_splat(near);
		}
		if (daylit)
		{
			// The shore of the open water: wet by it, and the waves washing
			// onto it (the water's side is drawn with the water).
			if (u_shore.x > 0.5 && u_shore.w > 0.5 && v_world.z < 96.0)
			{
				vec4 shoreAt = texture2DLod(s_shore, shoreAcross(v_world.xy), 0.0);
				float edge = (shoreAt.r * 2.0 - 1.0) * u_shore.y;
				float open = smoothstep(1100.0, 1800.0, shoreAt.g * u_shore.y);
				if (edge > -240.0 && open > 0.0)
				{
					vec3 lit = u_ambient.rgb + u_direct.rgb * max(u_daylight.z, 0.0);
					vec2 wash = shoreWash(edge, v_world.xy, u_water.y) * open;
					wash.x *= foamShare();
					color.rgb *= 1.0 - 0.3 * open * (1.0 - smoothstep(-220.0, -60.0, edge));
					color.rgb = mix(color.rgb, u_waterColour.rgb * lit * 1.2, wash.y * 0.55);
					color.rgb = mix(color.rgb, lit * 1.05, wash.x);
				}
			}
			// Wet after rain: what faces up darker, as soaked ground is.
			if (u_clouds.z > 0.0 && !waterFace && dot(v_face.xyz, v_face.xyz) > 0.0001)
			{
				color.rgb *= 1.0 - 0.35 * u_clouds.z * smoothstep(0.3, 0.9, normalize(v_face.xyz).z);
			}
			// Water: the sea, the rivers, the wells and the fountains, under
			// waves that mirror the sky (water.sh).
			if (waterFace)
			{
				vec3 towardsEye = u_eye.xyz - v_world;
				float far = length(towardsEye);
				vec4 haze = vec4(u_mist.rgb, skyMistShare(u_mist.w));
				// By the shore (the sea's and the rivers' water, not a well's): the
				// shallow water lighter; where the water about is open (the sea,
				// not a river), the waves' foam running in to the land and a
				// broken line of it where they break; in a river, its current.
				vec3 lit = u_ambient.rgb + u_direct.rgb * max(u_daylight.z, 0.0);
				float shallow = 0.0;
				float foam = 0.0;
				float river = 0.0;
				vec2 down = vec2(1.0, 0.0);
				if (u_shore.x > 0.5 && abs(v_world.z) < 16.0)
				{
					vec4 shoreAt = texture2DLod(s_shore, shoreAcross(v_world.xy), 0.0);
					float edge = (shoreAt.r * 2.0 - 1.0) * u_shore.y;
					float land = max(edge, 0.0);
					float open = smoothstep(1100.0, 1800.0, shoreAt.g * u_shore.y);
					shallow = 1.0 - smoothstep(0.0, 1400.0, land);
					foam = shoreWash(edge, v_world.xy, u_water.y).x * open * foamShare();
					vec2 flow = shoreAt.ba * 2.0 - 1.0;
					river = (1.0 - open) * smoothstep(0.3, 0.6, length(flow));
					down = length(flow) > 0.001 ? normalize(flow) : down;
				}
				vec4 waves = seaWaves(v_world.xy, sideX, sideY, down, river);
				// A fountain's water falling into its pool.
				vec3 splash = splashes(v_world, waves.xy, max(length(sideX), length(sideY)));
				waves.xy += splash.xy;
				foam = max(foam, splash.z);
				vec3 normal = wavesNormal(waves);
				// The shores, the houses and the trees mirrored, where the water
				// lies at the level they were mirrored at (not a well's), shaken
				// by the waves; the picture is upside down.
				vec4 near = vec4_splat(0.0);
				if (u_reflect.x > 0.5 && abs(v_world.z - u_reflect.w) < 16.0)
				{
					vec2 uv = gl_FragCoord.xy * u_reflect.yz + normal.xy * 0.05;
					near = texture2DLod(s_reflection, vec2(uv.x, 1.0 - uv.y), 0.0);
				}
				color.rgb = mix(color.rgb, color.rgb * 1.4 + vec3(0.03, 0.08, 0.07) * lit, shallow * 0.55);
				color.rgb = waterSurface(color.rgb, v_world, towardsEye / max(far, 1.0), normal, waves.z + waves.w, haze, near);
				float sunOn = sunlit(v_world, v_face.xyz) * cloudLight(v_world) * (1.0 - 0.7 * clamp(u_mist.w, 0.0, 1.0));
				if (u_sun.w > 0.5)
				{
					// The solar reflection cannot use the moon's shadow map.
					// Lose the glint as the two sources exchange dominance.
					sunOn *= smoothstep(0.0, 0.16, dot(u_direct.rgb, vec3_splat(1.0))) *
					         smoothstep(0.98, 1.0, dot(u_daylight.xyz, u_sun.xyz));
				}
				color.rgb += sunOnWater(towardsEye / max(far, 1.0), waves, sunOn) * (1.0 - near.a * 0.5);
				color.rgb = mix(color.rgb, lit * 1.05, foam);
			}
		}
		if (!physical)
		{
			color.rgb = color.rgb * keptLight + unlit * fire.rgb;
		}
		// Still water: the world mirrored in it over the bottom (the walls,
		// the fires, what stands by), shaken by the surface; the more, the
		// lower the eye looks across it.
		if (stillFace && u_reflect.x > 0.5 && abs(v_world.z - u_reflect.w) < 16.0)
		{
			vec3 toEye = normalize(u_eye.xyz - v_world);
			float mirrors = 0.35 + 0.6 * pow(1.0 - max(toEye.z, 0.0), 4.0);
			vec2 uv = gl_FragCoord.xy * u_reflect.yz + still.xy * 0.04;
			vec4 seen = texture2DLod(s_reflection, vec2(uv.x, 1.0 - uv.y), 0.0);
			color.rgb = mix(color.rgb, seen.rgb, mirrors * seen.a);
		}
	}
	if (u_shadowPoint.w > 0.5)
	{
		float lit = sunlit(u_shadowPoint.xyz, vec3_splat(0.0));
		if (u_shadow.z > 0.5)
		{
			lit *= cloudLight(u_shadowPoint.xyz);
		}
		gl_FragColor = color * vec4(mix(u_shade.rgb, u_color.rgb, lit), u_color.a);
	}
	else
	{
		gl_FragColor = color * u_color;
	}
	// Opaque main-pass ground writes to RGBA16F. Mark only these banks
	// for gentler contact shading. The mirror needs ordinary coverage.
	if (bank > 0.0 && u_clip.x < 0.5)
	{
		gl_FragColor.a = 1.0 + bank;
	}
	// A sprite: our fires' light at its middle, shadowed.
	if (u_firePoint.w > 0.0)
	{
		vec4 fire = fireLight(u_firePoint.xyz, vec3_splat(0.0), vec3_splat(0.0), u_firePoint.w, material);
		gl_FragColor.rgb = gl_FragColor.rgb * mix(1.0, FIRE_SHADOW_KEEPS, fire.w) + color.rgb * fire.rgb;
	}
	if (falling > 0.0)
	{
		gl_FragColor.rgb = mix(gl_FragColor.rgb, fallingWater(painted, u_color.rgb, v_world), falling);
	}
	if (modern && skinnedMesh && u_uvOffset.z >= 1.0)
	{
		// The visible shell has its own depth pass. Preserve its texture
		// density, with grazing light along the edge of water and vapour.
		float kind = floor(u_uvOffset.z);
		float pulse = fract(u_uvOffset.z) * 2.0;
		vec3 viewRay = u_eye.xyz - v_world;
		float edge = 1.0 - clamp(abs(dot(detailNormal, viewRay)) / max(length(viewRay), 0.01), 0.0, 1.0);
		edge = edge * edge;
		float dense = smoothstep(0.52, 1.0, color.a);
		if (kind < 2.0)
		{
			gl_FragColor.rgb = gl_FragColor.rgb * 0.70 + painted * (0.24 + 0.12 * pulse)
			    + vec3(0.18, 0.37, 0.47) * (0.14 + 0.80 * edge);
			gl_FragColor.a = clamp(0.23 + 0.48 * dense + 0.22 * edge, 0.12, 0.88);
		}
		else if (kind < 3.0)
		{
			gl_FragColor.rgb = painted * (1.10 + 0.21 * pulse) + vec3(0.26, 0.11, 0.018) * edge;
			gl_FragColor.a = 0.41 + 0.59 * dense;
		}
		else if (kind < 4.0)
		{
			gl_FragColor.rgb = gl_FragColor.rgb + painted * 0.09 + vec3(0.33, 0.43, 0.49) * edge;
			gl_FragColor.a = min(0.98, 0.36 + 0.48 * dense + 0.36 * edge);
		}
		else
		{
			float cloud = 1.0 - smoothstep(0.94, 0.99, color.a);
			gl_FragColor.rgb += cloud * painted * (0.12 + edge * 0.46);
			gl_FragColor.a = mix(1.0, 0.24 + 0.58 * dense, cloud);
		}
	}
	if (surface && u_uvOffset.w > 7.5)
	{
		gl_FragColor.rgb = roomWindow(gl_FragColor.rgb, v_world, normal, v_texcoord0, u_roomOutside,
		                                u_roomGlass, u_water.y);
		if (modern && u_ambient.w < -0.5)
		{
			// The panes stand before the sky itself, brighter than any wall it
			// lights. After dark they keep only the blue of the night.
			float day = smoothstep(-0.14, 0.20, u_roomOutside.w);
			float low = day * (1.0 - smoothstep(0.05, 0.30, u_roomOutside.w));
			vec3 behind = mix(vec3(0.030, 0.045, 0.085), vec3(2.1, 2.5, 2.9), day * day);
			behind *= mix(vec3_splat(1.0), vec3(1.20, 0.84, 0.60), low);
			behind *= 1.0 - 0.38 * max(u_roomOutside.x, u_roomOutside.y);
			gl_FragColor.rgb = sqrt(linearLight(gl_FragColor.rgb) + linearLight(painted) * behind);
		}
	}
	if (modern && u_lighting.w >= 0.0 && u_skyEvents.x > 0.0)
	{
		// The front edge of the same flash seen in the clouds. Its bearing
		// stays in map space as the player turns, including in reflections.
		vec3 strike = normalize(vec3(cos(u_skyEvents.y), sin(u_skyEvents.y), 0.72));
		vec3 face = v_face.xyz / max(0.001, length(v_face.xyz));
		float incidence = max(0.0, dot(face, strike));
		float power = (0.28 + 0.72 * incidence) * u_skyEvents.x;
		vec3 bounce = vec3(0.48, 0.60, 0.82) * (painted + 0.13);
		gl_FragColor.rgb += (1.0 - clamp(gl_FragColor.rgb, 0.0, 1.0)) * bounce * power;
	}
	// A turn changes view depth, but not the path through the outdoor air.
	bool openAir = modern && u_lighting.w >= 0.0;
	float eyeDistance = openAir ? distance(v_world, u_eye.xyz) : v_shade.x;
	const float clearRange = 400.0;
	if (openAir && !waterFace && eyeDistance > clearRange)
	{
		// Air between the eye and a distant surface. Keep the player's
		// immediate surroundings clear, and leave the map fog in charge.
		vec3 direction = (v_world - u_eye.xyz) / eyeDistance;
		float range = eyeDistance - clearRange;
		float airShare = (1.0 - exp(-range * airExtinction(direction, range))) * (1.0 - 0.72 * u_mist.w);
		// Keep the low haze on level and downward views. Above it the
		// air on a distant ridge has the colour of the sky at that height.
		float hazeHeight = mix(0.067, direction.z, smoothstep(0.067, 0.15, direction.z));
		vec3 haze = air(normalize(vec3(direction.xy, hazeHeight)), u_sun.xyz, visibleMoonlight());
		gl_FragColor.rgb = mix(gl_FragColor.rgb, haze, airShare * 0.89);
	}
	// Where the sphere of a spell's reach meets the face: a green line some
	// two pixels wide at any distance; green waves run within it from its edge to its centre.
	if (u_reach.w > 0.0)
	{
		float away = distance(v_world, u_reach.xyz) - u_reach.w;
		float stroke = 1.0 - smoothstep(0.0, 2.0 * fwidth(away), abs(away));
		// Within it, green waves running from its edge in to its centre, one a
		// second, 256 apart.
		if (away < 0.0)
		{
			float crest = 0.5 + 0.5 * sin(6.2831853 * (-away / 256.0 - u_reachWave.x));
			gl_FragColor.rgb = mix(gl_FragColor.rgb, vec3(0.1, 1.0, 0.2), 0.04 + 0.2 * crest * crest);
		}
		gl_FragColor.rgb = mix(gl_FragColor.rgb, vec3(0.2, 1.0, 0.3), stroke);
	}
	float t = clamp((max(abs(v_world.x), abs(v_world.y)) - u_fogEdge.x) / u_fogEdge.y, 0.0, 1.0);
	vec3 horizon = u_fog.rgb;
	if (modern && u_fog.w > 0.0 && t > 0.0)
	{
		horizon = horizonFog(v_world.xy - u_eye.xy, horizon);
	}
	gl_FragColor.rgb = mix(gl_FragColor.rgb, horizon, t * t * (3.0 - 2.0 * t) * u_fog.w);
	if (u_mist.w > 0.0)
	{
		float span = max(u_mistRange.y - u_mistRange.x, 1.0);
		float m = clamp((eyeDistance - u_mistRange.x) / span, 0.0, 1.0) * u_mist.w;
		if (openAir && u_clip.x > 0.5 && u_eye.z < u_clip.y)
		{
			// The mirrored eye sees the whole path. The water will add
			// the mist up to its surface, so leave only the rest here.
			float depth = u_clip.y - u_eye.z;
			float toWater = eyeDistance * (depth / max(depth, v_world.z - u_eye.z));
			float front = clamp((toWater - u_mistRange.x) / span, 0.0, 1.0) * u_mist.w;
			m = (m - front) / max(1.0 - front, 0.00001);
		}
		gl_FragColor.rgb = mix(gl_FragColor.rgb, u_mist.rgb, m);
	}
}
