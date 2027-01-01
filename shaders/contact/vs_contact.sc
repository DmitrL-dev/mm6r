$input a_position, a_texcoord0
$output v_world, v_texcoord0

// The band on the soil along the feet of the walls (assets::GroundContact),
// in map units. Its texture coordinates are how far across the band a point
// lies and how much the wall darkens it, or below 0 how worn the ground is. On
// the floor of a room (render::roomContact) the first is 2 and the second the
// share of the room the furniture hides.

#include <bgfx_shader.sh>

void main()
{
	gl_Position = mul(u_viewProj, vec4(a_position, 1.0));
	v_world = a_position;
	v_texcoord0 = a_texcoord0;
}
