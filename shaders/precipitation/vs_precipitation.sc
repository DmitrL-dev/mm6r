$input a_position, a_texcoord0, a_texcoord1
$output v_drop, v_light

#include <bgfx_shader.sh>

void main()
{
	gl_Position = mul(u_viewProj, vec4(a_position, 1.0));
	v_drop = a_texcoord0;
	v_light = a_texcoord1;
}
