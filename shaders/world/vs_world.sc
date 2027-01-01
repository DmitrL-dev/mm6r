$input a_position, a_texcoord0, a_texcoord1, a_texcoord2, a_texcoord3
$output v_texcoord0, v_world, v_shade, v_face, v_range

// World geometry in map units, projected by the view matrices. Passes on the
// position in the world and, for the lighting, the view depth and the
// darkness of the sector (a_texcoord1), and the face's plane and sector
// (a_texcoord2), and the range of its texture coordinates (a_texcoord3,
// assets::WorldVertex).

#include <bgfx_shader.sh>
#include "clue.sh"

uniform vec4 u_uvOffset; // xy: added to the texture coordinates (flowing water), z: depth push (terrain)
uniform vec4 u_water; // y: seconds, zw: the wind

void main()
{
	// w = -2: a ground patch in world coordinates. Lower its edge out of
	// sight before replacing the outer ring three terrain cells away.
	vec3 position = a_position;
	vec4 face = a_texcoord2;
	if (u_uvOffset.w > 6.5 && u_uvOffset.w < 7.5)
	{
		position = clueVertex(position, a_texcoord3, u_water.y, face);
	}
	if (u_uvOffset.w < -1.5)
	{
		if (a_texcoord0.x < 0.5)
		{
			// Wind bends the tips and leaves the roots in the terrain.
			float height = 1.5 - 2.0 * a_texcoord0.y;
			vec2 wind = u_water.zw;
			float t = u_water.y * 1.5707963;
			float gust = sin(dot(position.xy, vec2(0.012, 0.019)) + t) + 0.43 * sin(t * 2.0 - position.x * 0.033);
			position.xy += height * height * (wind * 4.5 + (vec2(0.91, 0.56) + wind) * gust * 2.35);
		}
		float clump = sin(position.x * 0.013) * sin(position.y * 0.023);
		// Delay short grass without steepening the fastest descent or shifting stones.
		float start = a_texcoord0.x < 0.5 ? 850.0 + clump * 100.0 : 630.0 + clump * 320.0;
		position.z -= 40.0 * smoothstep(start, 1490.0, length(position.xy - u_uvOffset.xy));
	}
	vec4 view = mul(u_modelView, vec4(position, 1.0));
	// Terrain is pushed away from the eye by a fraction of its distance, so
	// that faces lying on it win the depth test, as when drawn after it.
	gl_Position = mul(u_proj, vec4(view.xyz * (1.0 + u_uvOffset.z), 1.0));
	vec2 offset = u_uvOffset.w < -0.5 ? vec2_splat(0.0) : u_uvOffset.xy;
	v_texcoord0 = a_texcoord0 + offset;
	v_world = position;
	v_shade = vec2(-view.z, a_texcoord1); // the view looks along -z
	v_face = face;
	// Local meshes use a rigid transform with uniform scale. Recover world
	// coordinates from the view to avoid the full u_model array per draw.
	if (u_uvOffset.w < -0.5 && u_uvOffset.w > -1.5)
	{
		v_shade.y = u_uvOffset.x;
		v_face.w = u_uvOffset.y;
		v_world = mul(u_invView, view).xyz;
		vec4 normal = mul(u_modelView, vec4(a_texcoord2.xyz, 0.0));
		v_face.xyz = normalize(mul(u_invView, normal).xyz);
	}
	v_range = a_texcoord3 + offset.xyxy;
}
