$input a_position, a_texcoord0, a_texcoord1
$output v_world, v_local, v_particle

// The quad a puff of smoke is drawn on (render::FireEffects::drawSmoke):
// positions in map units, projected by the world view's matrices; the
// fragment shader casts its ray through the puff from the eye to the point
// on the quad.

#include <bgfx_shader.sh>

void main()
{
	gl_Position = mul(u_viewProj, vec4(a_position, 1.0));
	v_world = a_position;
	v_local = a_texcoord0;
	v_particle = a_texcoord1;
}
