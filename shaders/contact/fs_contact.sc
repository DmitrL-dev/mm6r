$input v_world, v_texcoord0

// Where a wall meets the ground half of the sky is hidden, and what drips
// from the eaves keeps the soil damp. Before a door the feet have worn it
// pale. Twice the result multiplies the picture of the ground beneath,
// whatever its material, so a half leaves it as it is.

#include <bgfx_shader.sh>

uniform vec4 u_contact;      // xyz: the eye, w: strength
uniform vec4 u_contactRange; // x: where the band begins to fade, y: where it is gone

float speck(vec2 cell)
{
	return fract(sin(dot(cell, vec2(12.9898, 78.233))) * 43758.5453);
}

float patches(vec2 at)
{
	vec2 cell = floor(at);
	vec2 f = at - cell;
	f = f * f * (3.0 - 2.0 * f);
	float low = mix(speck(cell), speck(cell + vec2(1.0, 0.0)), f.x);
	float high = mix(speck(cell + vec2(0.0, 1.0)), speck(cell + vec2(1.0, 1.0)), f.x);
	return mix(low, high, f.y);
}

void main()
{
	float away = clamp(v_texcoord0.x, 0.0, 1.0);
	float seen = 1.0 - smoothstep(u_contactRange.x, u_contactRange.y, distance(v_world, u_contact.xyz));

	// On the floor of a room (render::kRoomContact) what the furniture hides
	// of it. The light that still gets in there has been on the wood.
	float hidden = step(1.5, v_texcoord0.x) * clamp(v_texcoord0.y, 0.0, 1.0) * u_contact.w * seen;
	vec3 floorLight = sqrt(vec3(1.0, 1.0, 1.0) - hidden * vec3(0.80, 0.85, 0.89));

	float amount = clamp(v_texcoord0.y, 0.0, 1.0) * u_contact.w * seen;

	// The occlusion is smooth. The edge of the damp wanders, the more the
	// farther out, and never reaches the end of the band.
	float open = 1.0 - away;
	float shade = open * open;
	float grain = 0.65 * patches(v_world.xy / 19.0) + 0.35 * patches(v_world.xy / 6.5);
	float damp = 1.0 - smoothstep(0.16, 0.58, away + 0.34 * (grain - 0.5));
	damp *= smoothstep(0.0, 0.25, open);
	vec3 soil = mix(vec3(1.0, 1.0, 1.0), vec3(0.86, 0.82, 0.77), damp * amount);

	// Dust and dry earth, trodden in. The path has no clean edge, and here
	// and there a patch of the old ground is left in it.
	float worn = clamp(-v_texcoord0.y, 0.0, 1.0) * u_contact.w * seen;
	float broad = patches(v_world.xy / 43.0 + 7.3);
	worn *= 1.0 - smoothstep(0.30, 0.92, away + 0.55 * (grain - 0.5) + 0.35 * (broad - 0.5));
	vec3 dust = vec3(1.24, 1.13, 0.98) * (0.91 + 0.18 * grain);
	soil *= mix(vec3(1.0, 1.0, 1.0), dust, worn);
	gl_FragColor = vec4(0.5 * soil * floorLight * (1.0 - 0.38 * shade * amount), 1.0);
}
