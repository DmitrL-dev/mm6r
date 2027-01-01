#ifndef MM6R_FOLIAGE_SH
#define MM6R_FOLIAGE_SH

// The vertices of what grows, for the visible world (vs_world) and for the
// depth seen from the sun (vs_cover_depth). Include after bgfx_shader.sh.

#include "wind.sh"

// A vertex of a ground patch, in world coordinates. `place` is u_uvOffset
// (xy the eye, w the ring) and `air` is u_water (y seconds, zw the wind).
// `reach` is a_texcoord1, a share of 1024 units (CoverVertex).
// Stones lie in the right half of the palette, except in the distant ring,
// whose palette holds the grass of several cells side by side.
vec3 coverVertex(vec3 position, vec2 uv, float reach, vec4 place, vec4 air)
{
	bool stone = uv.x >= 0.5 && place.w > -2.4;
	// Fade by the root's place, not the bent tip's.
	float away = length(position.xy - place.xy);
	float drop = coverDrop(place.w, position.xy, away, 1024.0 * reach, stone);
	if (!stone)
	{
		// The low sward has less to bend, and stands in the lee of the tufts.
		float height = clamp(1.5 - 2.0 * uv.y, 0.0, 1.0);
		height *= place.w < -2.1 && place.w > -2.4 ? 0.64 : 1.0;
		position += grassWind(position.xy, height, air.zw, air.y);
	}
	position.z -= drop;
	return position;
}

// The view position of a plant's vertex, moved by the wind. `give` is in the
// units of the model (Volume::upload). The displacement is found in the
// world and turned back by the transpose of the rotation in u_invView, which
// keeps u_view and the u_model array out of the uniforms of every draw.
vec4 plantView(vec4 view, vec3 give, vec4 air)
{
	vec3 root = mul(u_invView, mul(u_modelView, vec4(0.0, 0.0, 0.0, 1.0))).xyz;
	vec3 at = mul(u_invView, view).xyz;
	float scale = length(mul(u_modelView, vec4(0.0, 0.0, 1.0, 0.0)).xyz);
	vec3 move = plantWind(root, at, give * scale, air.zw, air.y);
	return vec4(view.xyz + mul(vec4(move, 0.0), u_invView).xyz, 1.0);
}

#endif // MM6R_FOLIAGE_SH
