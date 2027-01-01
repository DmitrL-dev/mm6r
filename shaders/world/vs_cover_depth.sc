$input a_position, a_texcoord0, a_texcoord1, a_texcoord2, a_texcoord3
$output v_texcoord0

// What grows, seen from the sun or the moon: bent by the wind exactly as
// vs_world.sc bends it, so that the shadows on the ground follow the crowns
// and the blades that cast them.

#include <bgfx_shader.sh>
#include "foliage.sh"

uniform vec4 u_uvOffset; // xy: the eye, w: -1.25 a plant, -2 and below a ring of ground cover
uniform vec4 u_water;    // y: seconds, zw: the wind

void main()
{
	vec4 view;
	if (u_uvOffset.w < -1.5)
	{
		vec3 position = coverVertex(a_position, a_texcoord0, a_texcoord1, u_uvOffset, u_water);
		view = mul(u_modelView, vec4(position, 1.0));
	}
	else
	{
		view = plantView(mul(u_modelView, vec4(a_position, 1.0)),
		                 vec3(a_texcoord1, a_texcoord3.z, a_texcoord2.w), u_water);
	}
	gl_Position = mul(u_proj, view);
	v_texcoord0 = a_texcoord0;
}
