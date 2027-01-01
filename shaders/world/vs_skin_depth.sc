$input a_position, a_texcoord0, a_texcoord1, a_texcoord2, a_texcoord3
$output v_texcoord0

#include "skin.sh"

void main()
{
	vec3 p = skinned(vec4(a_position, 1.0), a_texcoord1, a_texcoord2.w, a_texcoord3.x);
	gl_Position = mul(u_viewProj, vec4(p, 1.0));
	v_texcoord0 = a_texcoord0;
}
