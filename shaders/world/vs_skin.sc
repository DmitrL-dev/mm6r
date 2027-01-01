$input a_position, a_texcoord0, a_texcoord1, a_texcoord2, a_texcoord3
$output v_texcoord0, v_world, v_shade, v_face, v_range

#include "skin.sh"

uniform vec4 u_uvOffset;

void main()
{
	v_world = skinned(vec4(a_position, 1.0), a_texcoord1, a_texcoord2.w, a_texcoord3.x);
	vec3 n = skinned(vec4(a_texcoord2.xyz, 0.0), a_texcoord1, a_texcoord2.w, a_texcoord3.x);
	vec4 view = mul(u_view, vec4(v_world, 1.0));
	gl_Position = mul(u_proj, view);
	v_texcoord0 = a_texcoord0;
	v_shade = vec2(-view.z, u_uvOffset.x);
	v_face = vec4(normalize(n), u_uvOffset.y);
	// Keep x above any roughness to bypass UV clamping. Only the skin
	// program passes the material in y (cornea +2, skin +1, hair -1).
	v_range = vec4(2.0, a_texcoord3.w, a_texcoord3.yz);
}
