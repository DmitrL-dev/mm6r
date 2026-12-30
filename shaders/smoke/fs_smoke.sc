$input v_world, v_local, v_particle

// A puff of the smoke a fireball leaves behind it (render::FireEffects::
// drawSmoke, 05-rendering.md, the user's wish): a soft, billowing ball,
// lit by the fire while it is young, then grey, thinning as it swells and
// rises, gone at the end of its life. Worked out for the ray from the eye
// through this pixel: how near it passes the puff's middle, in units of its
// radius, with the billows of a noise turning slowly. Out: the light
// (premultiplied) and how much it covers.

#include <bgfx_shader.sh>

uniform vec4 u_puffAt;   // xyz: the puff's middle, w: its radius (map units)
uniform vec4 u_puffLook; // x: its age, 0..1 of its life, y: its seed, z: seconds (its own)
uniform vec4 u_puffEye;  // xyz: the eye

#include "fire.sh"

// A moving ember sweeps a capsule along its velocity. Its hot core cools
// through amber into deep red. A wider, dim halo softens subpixel streaks.
vec4 coal(vec2 p, float age, float travel, float strength)
{
	float y = p.y * (1.0 + travel);
	vec2 d = vec2(p.x, max(abs(y) - travel, 0.0));
	float r2 = dot(d, d);
	float core = exp(-24.0 * r2) * (1.0 + 0.32 * p.y);
	float halo = exp(-5.5 * r2) * 0.23;
	float exposure = 1.0 / (1.0 + travel * 0.70);
	vec3 hot = fireColour(0.96 - age * 0.71);
	return vec4((core + halo) * hot * (2.45 * exposure * strength), 0.0);
}

// The hot column shears the inner smoke faster than its perimeter. Turn
// and stretch the density field as the puff expands, letting the fire
// scatter through the lower part before it cools into grey soot.
vec4 wisp(vec2 p, float age, float spin, float strength)
{
	float r2 = dot(p, p);
	if (r2 >= 1.0)
	{
		discard;
	}
	float turn = spin + sin(spin) * age * (3.6 - 2.8 * r2);
	vec2 axis = vec2(cos(turn), sin(turn));
	vec2 q = vec2(dot(p, axis), dot(p, vec2(-axis.y, axis.x)));
	vec3 domain = vec3(q * vec2(1.75, 2.2), spin * 7.0 + age * 1.6);
	float volume = fireFbm2(domain) + 0.12 * fireNoise(domain * 4.1 + 19.0);
	float density = smoothstep(0.17, 0.74, volume) * (1.0 - smoothstep(0.12, 1.0, r2));
	float opacity = 1.0 - exp(-strength * density * (1.7 - 0.9 * age));
	float warm = exp(-4.5 * age) * (1.0 - 0.65 * p.y);
	vec3 soot = vec3(0.145, 0.148, 0.157) * (0.66 + volume);
	vec3 scattered = soot + vec3(1.35, 0.49, 0.095) * warm;
	return vec4(scattered * opacity, opacity);
}

void main()
{
	// Zero selects the original volumetric fireball trail.
	if (v_particle.w > 0.5)
	{
		if (v_particle.w < 1.5)
		{
			gl_FragColor = coal(v_local, v_particle.x, v_particle.y, v_particle.z);
		}
		else
		{
			gl_FragColor = wisp(v_local, v_particle.x, v_particle.y, v_particle.z);
		}
		return;
	}
	vec3 dir = normalize(v_world - u_puffEye.xyz);
	vec3 from = (u_puffEye.xyz - u_puffAt.xyz) / u_puffAt.w;
	vec3 nearest = from - dir * dot(from, dir);
	float r = length(nearest);
	if (r >= 1.0)
	{
		discard;
	}
	float age = u_puffLook.x;
	float seed = u_puffLook.y;
	vec3 p = nearest * 1.7 + vec3(seed * 17.0, seed * 31.0, seed * 7.0 - u_puffLook.z * 0.35);
	float billow = fireFbm4(p);
	float body = 1.0 - smoothstep(0.2, 1.0, r + (0.5 - billow) * 0.7);
	float covers = body * pow(1.0 - age, 1.4) * 0.6;
	if (covers < 0.004)
	{
		discard;
	}
	vec3 grey = vec3(0.21, 0.2, 0.19) * (0.7 + 0.6 * billow);
	vec3 glow = fireColour(clamp(0.7 - age * 1.5, 0.0, 1.0)) * max(1.0 - age * 3.0, 0.0);
	gl_FragColor = vec4((grey + glow) * covers, covers);
}
