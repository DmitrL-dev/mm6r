$input a_position, a_texcoord0, a_texcoord1, a_texcoord2, a_texcoord3
$output v_texcoord0, v_world

#include "skin.sh"

void main()
{
	v_world = skinned(vec4(a_position, 1.0), a_texcoord1, a_texcoord2.w, a_texcoord3.x);
	gl_Position = mul(u_viewProj, vec4(v_world, 1.0));
	v_texcoord0 = a_texcoord0;
}
