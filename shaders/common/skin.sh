// bgfx 1.129's desktop GL backend does not report vertex texture support.
// Keep its existing uniform palette. Vulkan must never allocate that array
// per draw, including the repeated draws into the shadow atlas.
#if BGFX_SHADER_LANGUAGE_GLSL
#define BGFX_CONFIG_MAX_BONES 20
#endif
#include <bgfx_shader.sh>

#if !BGFX_SHADER_LANGUAGE_GLSL
SAMPLER2D(s_bones, 15);
uniform vec4 u_boneRow; // x: centre of the actor's row, y: width of one texel
#endif

vec3 jointPoint(vec4 bindPoint, float joint)
{
#if BGFX_SHADER_LANGUAGE_GLSL
	return mul(u_model[int(joint)], bindPoint).xyz;
#else
	// Each affine transform is stored as three consecutive RGBA32F texels.
	// The fourth component of bindPoint selects position (1) or normal (0).
	vec2 sampleAt = vec2((joint * 3.0 + 0.5) * u_boneRow.y, u_boneRow.x);
	vec2 stepUV = vec2(u_boneRow.y, 0.0);
	vec4 x = texture2DLod(s_bones, sampleAt, 0.0);
	vec4 y = texture2DLod(s_bones, sampleAt + stepUV, 0.0);
	vec4 z = texture2DLod(s_bones, sampleAt + 2.0 * stepUV, 0.0);
	return vec3(dot(x, bindPoint), dot(y, bindPoint), dot(z, bindPoint));
#endif
}

vec3 skinned(vec4 bindPoint, float first, float second, float blend)
{
	vec3 a = jointPoint(bindPoint, first);
	vec3 b = jointPoint(bindPoint, second);
	return mix(a, b, blend);
}
