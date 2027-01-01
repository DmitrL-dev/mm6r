$input a_position, a_texcoord0, a_texcoord1, a_texcoord2, a_texcoord3
$output v_texcoord0, v_world, v_shade, v_face, v_range

// World geometry in map units, projected by the view matrices. Passes on the
// position in the world and, for the lighting, the view depth and the
// darkness of the sector (a_texcoord1), and the face's plane and sector
// (a_texcoord2), and the range of its texture coordinates (a_texcoord3,
// assets::WorldVertex).

#include <bgfx_shader.sh>
#include "clue.sh"
#include "foliage.sh"

uniform vec4 u_uvOffset; // xy: added to the texture coordinates (flowing water), z: depth push (terrain)
uniform vec4 u_water; // y: seconds, zw: the wind

void main()
{
	vec3 position = a_position;
	vec4 face = a_texcoord2;
	if (u_uvOffset.w > 6.5 && u_uvOffset.w < 7.5)
	{
		position = clueVertex(position, a_texcoord3, u_water.y, face);
	}
	// w = -2 and below: a ground patch in world coordinates.
	if (u_uvOffset.w < -1.5)
	{
		position = coverVertex(position, a_texcoord0, a_texcoord1, u_uvOffset, u_water);
	}
	vec4 view = mul(u_modelView, vec4(position, 1.0));
	// w = -1.25: a tree or flowers, swaying about a root that stays put.
	if (u_uvOffset.w < -1.2 && u_uvOffset.w > -1.4)
	{
		view = plantView(view, vec3(a_texcoord1, a_texcoord3.z, a_texcoord2.w), u_water);
	}
	// Terrain is pushed away from the eye by a fraction of its distance, so
	// that faces lying on it win the depth test, as when drawn after it.
	gl_Position = mul(u_proj, vec4(view.xyz * (1.0 + u_uvOffset.z), 1.0));
	vec2 offset = u_uvOffset.w < -0.5 ? vec2_splat(0.0) : u_uvOffset.xy;
	v_texcoord0 = a_texcoord0 + offset;
	v_world = position;
	v_shade = vec2(-view.z, u_uvOffset.w < -1.5 ? 0.0 : a_texcoord1); // the view looks along -z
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
