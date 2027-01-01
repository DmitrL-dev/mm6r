// What years of rain have done to a building (fs_world.sc). `coarse` and
// `fine` are two scales of the detail texture, -1 to 1: slopes, grain, value.

// The height of a wall above the soil in map units. GroundLevel::mark keeps
// -(8192 + height) in the sector darkness, which outdoor models do not use.
// A wall without a mark counts as far above the ground.
float soilClearance(float darkness)
{
	return darkness < -4095.0 ? -darkness - 8192.0 : 4096.0;
}

// Rain throws the soil against the foot of a wall, knee high and never along
// a straight line. Damp keeps it dark and lets moss grow in the lowest part.
// Higher up the water draws faint streaks (`streak`, the detail stretched
// down the wall). Returns how open the wall is to the light of the sky.
float weatherWall(float clearance, vec4 coarse, vec4 fine, float streak, float wet,
                  inout vec3 rgb, inout float rough)
{
	rgb *= 1.0 + 0.085 * streak;
	float reach = max(36.0 + 24.0 * coarse.a + 11.0 * fine.a, 12.0);
	float splash = 1.0 - smoothstep(-4.0, reach, clearance);
	if (splash <= 0.0)
	{
		return 1.0;
	}
	float mud = splash * (0.24 + 0.46 * splash);
	rgb *= mix(vec3_splat(1.0), vec3(0.52, 0.43, 0.34), mud);
	float moss = splash * splash * smoothstep(0.02, 0.50, fine.a + 0.6 * coarse.b);
	rgb = mix(rgb, dot(rgb, vec3(0.27, 0.61, 0.12)) * vec3(0.74, 1.02, 0.50), 0.42 * moss);
	rough = mix(rough, 0.92 - 0.34 * wet, 0.6 * splash);
	return mix(0.64, 1.0, smoothstep(-4.0, 46.0, clearance));
}

// Lichen settles on old roofs, in patches, and dulls them.
void weatherRoof(float slope, vec4 coarse, vec4 fine, inout vec3 rgb, inout float rough)
{
	float pitch = smoothstep(0.28, 0.52, slope) * (1.0 - smoothstep(0.935, 0.985, slope));
	float lichen = pitch * smoothstep(-0.08, 0.58, coarse.a + 0.55 * fine.a);
	rgb *= 1.0 + pitch * (0.11 * coarse.b + 0.07 * fine.a);
	rgb = mix(rgb, dot(rgb, vec3(0.27, 0.61, 0.12)) * vec3(1.04, 1.10, 0.76), 0.30 * lichen);
	rough += 0.11 * lichen;
}
