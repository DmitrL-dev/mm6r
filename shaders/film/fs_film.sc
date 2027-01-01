$input v_color0, v_texcoord0

// A film's frame made larger (render::Canvas::film): a Catmull-Rom cubic over
// the 4x4 texels round the point. At the frame's own size it gives back its
// texels as they are. The two middle rows and columns are read between
// texels in one go by the linear sampler, so nine reads do for sixteen.

#include <bgfx_shader.sh>

SAMPLER2D(s_texture, 0);
uniform vec4 u_film; // xy: the frame's size in texels; zw: one over it

void main()
{
	vec2 at = v_texcoord0 * u_film.xy;
	vec2 texel = floor(at - vec2(0.5, 0.5)) + vec2(0.5, 0.5);
	vec2 f = at - texel;
	vec2 w0 = f * (f * (1.0 - 0.5 * f) - 0.5);
	vec2 w1 = f * f * (1.5 * f - 2.5) + 1.0;
	vec2 w2 = f * (f * (2.0 - 1.5 * f) + 0.5);
	vec2 w3 = f * f * (0.5 * f - 0.5);
	vec2 w12 = w1 + w2;

	vec2 p0 = (texel - vec2(1.0, 1.0)) * u_film.zw;
	vec2 p12 = (texel + w2 / w12) * u_film.zw;
	vec2 p3 = (texel + vec2(2.0, 2.0)) * u_film.zw;

	vec3 top = texture2DLod(s_texture, vec2(p0.x, p0.y), 0.0).rgb * w0.x
	         + texture2DLod(s_texture, vec2(p12.x, p0.y), 0.0).rgb * w12.x
	         + texture2DLod(s_texture, vec2(p3.x, p0.y), 0.0).rgb * w3.x;
	vec3 middle = texture2DLod(s_texture, vec2(p0.x, p12.y), 0.0).rgb * w0.x
	            + texture2DLod(s_texture, vec2(p12.x, p12.y), 0.0).rgb * w12.x
	            + texture2DLod(s_texture, vec2(p3.x, p12.y), 0.0).rgb * w3.x;
	vec3 bottom = texture2DLod(s_texture, vec2(p0.x, p3.y), 0.0).rgb * w0.x
	            + texture2DLod(s_texture, vec2(p12.x, p3.y), 0.0).rgb * w12.x
	            + texture2DLod(s_texture, vec2(p3.x, p3.y), 0.0).rgb * w3.x;
	vec3 colour = top * w0.y + middle * w12.y + bottom * w3.y;
	gl_FragColor = vec4(clamp(colour, 0.0, 1.0) * v_color0.rgb, v_color0.a);
}
