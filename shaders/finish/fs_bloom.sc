$input v_texcoord0

#include <bgfx_shader.sh>

SAMPLER2D(s_worldColour, 0);

// Keep the colour of bright sources. Limit the contribution of isolated
// glints before downsampling so that they do not flash as the eye moves.
vec3 bright(vec2 uv)
{
	vec3 c = clamp(texture2DLod(s_worldColour, uv, 0.0).rgb, vec3_splat(0.0), vec3_splat(2.4));
	float peak = max(max(c.r, c.g), c.b);
	float amount = max(peak - 0.69, 0.0) * smoothstep(0.69, 0.94, peak);
	return c * amount / max(peak, 0.001);
}

void main()
{
	vec2 p = v_texcoord0;
	vec2 d = 1.0 / vec2(textureSize(s_worldColour, 0));
	vec3 colour = bright(p + d) + bright(p - d);
	colour += bright(p + vec2(d.x, -d.y)) + bright(p + vec2(-d.x, d.y));
	// The alpha belongs to the light in the air (fs_shafts.sc): none here.
	gl_FragColor = vec4(colour * 0.25, 0.0);
}
