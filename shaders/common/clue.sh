#ifndef MM6R_CLUE_SH
#define MM6R_CLUE_SH

// Dampness, frost, signed coin moisture times (1 + contacts), thunder impulse.
// Only the evidence uses the negative Y of an unclamped texture range.
uniform vec4 u_clueWeather;

#if BGFX_SHADER_TYPE_VERTEX
// Silver and lead heights, lid angle, signed draught in world space.
// Keeping this vertex-only saves a 256-byte alignment step in the Vulkan fragment block.
uniform vec4 u_counterMotion;

vec3 clueVertex(vec3 position, vec4 mark, float seconds, inout vec4 face)
{
	if (mark.x > mark.z && mark.y < -6.5)
	{
		if (mark.y < -8.5)
		{
			vec2 p = (mark.xz - vec2(2.0, -2.0)) * 32.0;
			float c = cos(u_counterMotion.z), s = sin(u_counterMotion.z);
			position.yz += vec2(c * p.x + s * p.y, c * p.y - s * p.x) - p;
			face.yz = vec2(c * face.y + s * face.z, c * face.z - s * face.y);
		}
		else
		{
			position.z += mark.y < -7.5 ? u_counterMotion.y : u_counterMotion.x;
		}
	}
	if (mark.x > mark.z && mark.y < -2.5 && mark.y > -3.5)
	{
		// The cord is pinned to the crossbar. The spoon hangs 45 units
		// below it, with a smaller, faster oscillation after a shock.
		float draught = u_counterMotion.w;
		float swing = draught * (0.065 + 0.040 * sin(seconds * 4.1));
		swing += 0.056 * u_clueWeather.w * sin(seconds * 7.2);
		float drop = 45.0 * mark.w;
		position.y += drop * sin(swing);
		position.z += drop * (1.0 - cos(swing));
	}
	return position;
}

#elif BGFX_SHADER_TYPE_FRAGMENT

void clueSurface(vec3 world, vec4 mark, float seconds, inout vec3 rgb, inout vec3 detailNormal,
                 inout float roughness, inout float metalness)
{
	if (mark.x <= mark.z || mark.y >= -0.5)
		return;

	float layer = -mark.y;
	float amount = mark.w;
	float damp = amount * u_clueWeather.x;
	float frost = amount * u_clueWeather.y;
	if (layer > 6.5)
	{
		if (layer < 8.5)
		{
			float moistureChange = u_clueWeather.z;
			float wet = clamp(damp + moistureChange, 0.0, 1.0);
			roughness = mix(layer < 7.5 ? 0.31 : 0.56, 0.17, wet);
			metalness = layer < 7.5 ? 0.88 : 0.69;
			rgb *= 1.0 - 0.15 * wet;
		}
	}
	else if (layer < 1.5)
	{
		// The fabric absorbs water at seams. A fine highlight also
		// catches on the rivets and wet wood along the barrel hoops.
		float grain = sin(world.x * 3.1 + world.z) * sin(world.z * 2.4 + world.y * 5.1);
		// A soaked garment can still be wet in a room on a sunny day.
		damp = max(damp, mark.z);
		// The towel stores the line between the pennies as its local X axis.
		// Their prints never overlap, so only evaluate the nearer one.
		float contacts = abs(u_clueWeather.z) - 1.0;
		if (mark.z < 0.0 && contacts > 0.0)
		{
			vec2 p = mark.xz - vec2(4.0, -4.0);
			float lead = step(0.5, p.x);
			p.x -= lead;
			float amountHere = clamp(contacts - lead, 0.0, 1.0);
			if (u_clueWeather.z > 0.0)
			{
				float edge = dot(p, p) + 0.008 * grain;
				float soak = amountHere * (1.0 - smoothstep(0.17, 0.23, edge));
				damp = mix(damp, 1.0, soak);
				rgb *= 1.0 - 0.10 * soak;
			}
			else
			{
				// Wiping brushes the nap sideways, towards the cup.
				vec2 wipe = vec2(p.x + (0.27 - 0.4 * lead) * p.y, p.y - 0.39) * vec2(8.0, 3.3);
				float nap = amountHere * (1.0 - smoothstep(0.20, 1.0, dot(wipe, wipe)));
				rgb *= 1.0 + 0.16 * nap;
			}
		}
		damp *= 0.87 + 0.13 * grain;
		rgb *= 1.0 - 0.29 * damp;
		roughness = mix(roughness, 0.21, damp);
	}
	else if (layer < 2.5)
	{
		// A broken crystalline fringe on the bevel, with clear gaps.
		float dendrite = sin(3.6 * world.x + world.z * 2.3 + sin(world.y * 3.0));
		float ice = frost * (0.65 + 0.35 * dendrite * dendrite);
		rgb = mix(rgb, vec3(0.75, 0.87, 0.92), ice * 0.79);
		roughness = mix(roughness, 0.32, ice);
		metalness *= 1.0 - ice;
	}
	else if (layer < 3.5)
	{
		roughness = mix(roughness, 0.26, 0.25 * amount + 0.48 * damp);
	}
	else if (layer < 4.5)
	{
		// The two unused bounds of the water disk store its coordinates.
		vec2 radial = mark.xz - vec2(2.0, -2.0);
		float r = length(radial);
		float crest = cos(43.0 * r - seconds * 19.0);
		float ripple = crest * (0.018 + u_clueWeather.w * 0.22) * (1.0 - smoothstep(0.76, 1.0, r));
		detailNormal = normalize(detailNormal + vec3(radial * ripple / max(0.07, r), 0.0));
		rgb += vec3(0.10, 0.14, 0.16) * max(0.0, ripple);
		roughness = 0.14;
		metalness = 0.0;
	}
	else
	{
		// Condensation softens the reflection at the glass perimeter.
		rgb = mix(rgb, vec3(0.51, 0.67, 0.71), 0.34 * damp + 0.21 * frost);
		roughness = 0.12 + 0.19 * damp + 0.20 * frost;
		metalness = 0.0;
		if (layer > 5.5)
		{
			float pulse = max(0.0, cos(seconds * 2.3));
			rgb += vec3(0.53, 0.39, 0.19) * amount * pow(pulse, 10.0);
		}
	}
}

#endif // BGFX_SHADER_TYPE_VERTEX
#endif // MM6R_CLUE_SH
