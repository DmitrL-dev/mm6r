$input v_drop, v_light

// v_drop: local coordinates, PrecipitationKind, shape parameter.
// v_light: incident light and coverage. Output is premultiplied.
#include <bgfx_shader.sh>

void main()
{
	vec2 p = v_drop.xy;
	float kind = v_drop.z;
	float form = v_drop.w;
	float r2 = dot(p, p);
	float opacity = v_light.w;
	vec3 light = v_light.rgb;

	if (kind < 0.5)
	{
		// A finite shutter softens the tail. Highlight the meniscus at
		// the leading end and a finer off-axis reflection down one side.
		float width = 1.0 - 0.28 * p.y;
		float x = p.x * width;
		float edge = max(abs(p.y) - 1.0 + form, 0.0) / form;
		float body = exp(-4.3 * (x * x + edge * edge));
		float tip = (p.y - 1.0 + form) / form;
		float rim = p.x - 0.21;
		float glint = exp(-19.0 * rim * rim) * (0.32 + exp(-2.0 * tip * tip));
		opacity *= body * smoothstep(-1.0, 0.42, p.y) * 0.85;
		light *= 0.76 + glint;
	}
	else if (kind < 1.5)
	{
		// The projected clump tumbles with its own basis. A hexagonal
		// contour folds into an airy disc beyond the focal plane.
		vec2 a = abs(p);
		float hex = max(a.y, dot(a, vec2(0.8660254, 0.5)));
		float facet = 1.0 - smoothstep(0.29, 0.76, hex);
		float core = mix(exp(-3.4 * r2), facet, form);
		float scatter = 1.0 - smoothstep(0.10, 1.0, r2);
		opacity *= scatter * (0.19 + 0.81 * core);
		light *= 1.0 + 0.16 * form * (p.x - p.y);
	}
	else if (kind < 2.5)
	{
		// A bead of spray catches more light on the turned-up edge.
		opacity *= exp(-4.7 * r2) * (1.0 - smoothstep(0.61, 1.0, r2));
		light *= 1.18 + 0.48 * p.y;
	}
	else if (kind < 3.5)
	{
		// Two capillary fronts. The opposite slope reflects a darker sky.
		// Widen a grazing crest by its pixel footprint while keeping flux.
		float r = sqrt(r2);
		float w = max(form, min(0.42, fwidth(r)));
		float crest = (r - 0.78) / w;
		float wake = (r - 0.54) / w;
		float lobe = exp(-1.6 * crest * crest);
		float echo = exp(-1.8 * wake * wake);
		opacity *= (lobe + 0.38 * echo) * min(1.0, form / w) * (1.0 - smoothstep(0.81, 1.0, r));
		light *= (0.78 + 0.55 * p.y) * (1.0 - 0.74 * echo);
	}
	else if (kind < 4.5)
	{
		// A drop just leaving a finger. Its clear centre transmits the
		// skin behind it, with a dark lower rim and a small window glint.
		float rim = smoothstep(0.16, 0.73, r2);
		vec2 toWindow = p - vec2(-0.26, 0.34);
		float glint = exp(-15.0 * dot(toWindow, toWindow));
		opacity *= (0.32 + 0.55 * rim + 0.59 * glint) * (1.0 - smoothstep(0.56, 1.0, r2));
		light *= 0.70 + glint * 1.85 + rim * (0.72 * p.y - 0.08);
	}
	else
	{
		// Goose down. Trace the barbs back to a bowed shaft so the
		// gaps sweep towards the tip, at different heights on each side.
		float x = p.x - 0.36 * (p.y * p.y - 0.28);
		float d = abs(x);
		float side = smoothstep(-0.08, 0.08, x);
		float root = p.y - d * (0.46 + 0.18 * p.y + 0.16 * d);
		float tufts = 17.0 * root + 2.6 * side + 0.84 * sin(6.0 * root);
		float split = smoothstep(0.16, 0.98, sin(tufts));
		// Let unresolved fibres merge into the soft fringe. Keep the
		// larger splits and the bare end of the quill at small sizes.
		float fine = 1.0 - smoothstep(0.027, 0.055, form);
		float fibre = fine * sin(43.0 * root + 1.7 * side + 0.8 * split);
		float width = sqrt(max(0.0, (0.97 - p.y) * (p.y + 0.81))) * (0.70 - 0.20 * p.y + 0.06 * side);
		float edge = d - width + smoothstep(0.10, 0.46, d) * (0.24 * split - 0.07 * fibre);
		float vane = 1.0 - smoothstep(-0.10 - form, 0.07 + form, edge);
		float fringe = 1.0 - smoothstep(-0.04, 0.25 + form, edge);
		float down = (0.62 * vane + 0.21 * fringe) * (1.0 - 0.24 * split + 0.10 * fibre);
		down *= smoothstep(-0.87, -0.57, root) * (1.0 - smoothstep(0.84, 0.98, p.y));
		down *= 1.0 - smoothstep(0.88, 1.0, abs(p.x));
		float stem = 0.048 - 0.025 * p.y;
		float shaft = 1.0 - smoothstep(stem - form, stem + form, d);
		shaft *= smoothstep(-1.0, -0.92, p.y) * (1.0 - smoothstep(0.50, 0.86, p.y));
		opacity *= mix(down, 1.0, shaft);
		// The turned-away vane catches cooler light than the ivory shaft.
		float shade = (1.0 - shaft) * (0.56 * side + 0.23 * d + 0.14 * split - 0.07 * fibre);
		light *= 1.0 - vec3(0.30, 0.24, 0.14) * max(0.0, shade);
	}
	gl_FragColor = vec4(light * opacity, opacity);
}
