// Depth of field for the browser build (scripts/post_fx.gd creates it on the web only). The
// Compatibility renderer that browsers get has no depth of field, and the town's look leans on the
// toy lens's blur of everything far away. This full-screen quad is drawn first in the transparent
// pass: it reads the opaque picture and its depth and blurs what lies beyond the lens's far distance,
// as Forward+ does (none at far_begin, full at far_end). Far blur only; the trail, halos and other
// transparent effects drawn after it stay sharp.
//
// Compatibility (Godot 4.7, drivers/gles3/shaders/scene.glsl) stores the picture sRGB-encoded and
// already multiplied by the environment's exposure, and every material's output goes through
// `*= exposure` and the sRGB encoding again on the way out. So the taps are decoded (and blurred as
// light), then divided by the exposure and encoded once more: written back unblurred, a pixel comes
// out as it went in (measured against no lens at all: shadows and middle tones within 1 of 255, the
// brightest lights within the few levels two captures differ by anyway). That holds while the
// environment's effects run in the post pass, as they do with the glow on (with the glow off,
// post_fx.gd turns on neutral adjustments for that), not when the scene shader tonemaps inline. It is
// Compatibility-only: Forward+ has its own depth of field, and stores the picture differently.
shader_type spatial;
render_mode unshaded, fog_disabled, shadows_disabled, depth_draw_never, depth_test_disabled, cull_disabled,
	blend_mix, skip_vertex_transform;

uniform sampler2D screen_tex : hint_screen_texture, filter_linear, repeat_disable;
uniform sampler2D depth_tex : hint_depth_texture, filter_nearest, repeat_disable;
uniform float far_begin = 32.0;
uniform float far_end = 54.0;
// The radius of the full blur in pixels (post_fx.gd WEB_DOF_RADIUS).
uniform float max_radius = 6.75;
// The environment's tonemap exposure (post_fx.gd keeps it current).
uniform float exposure = 1.0;
// 1: the blur amount in red. 2: every pixel written back unblurred (must match no lens at all).
uniform int debug_view = 0;
// The far blur on or off (the Options' Depth of field); the haze below works either way.
uniform bool blur_on = true;
// The browser's stand-in for the desktop's volumetric fog (post_fx.gd WEB_FOG; Compatibility has none): the
// picture eases toward a blue haze, as light (before the exposure), by fog_max * (1 - exp(-distance / fog_reach)).
// The sky stays clear, as the desktop's fog leaves it (sky_affect 0). fog_max 0: off.
uniform vec3 fog_light = vec3(0.0);
uniform float fog_reach = 25.0;
uniform float fog_max = 0.0;

const int TAPS = 32;

void vertex() {
	// Pinned to the whole screen whatever the camera does.
	POSITION = vec4(VERTEX.xy, 0.5, 1.0);
}

vec3 to_light(vec3 c) {
	return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c));
}

// Unclamped: a lit window's light over the exposure is above 1, and the renderer's decode extends there.
vec3 to_srgb(vec3 c) {
	c = max(c, vec3(0.0));
	return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c));
}

// The distance in front of the camera of the opaque surface at uv. A perspective projection's
// view-space z and w depend only on the depth, so k holds the four entries of the inverse
// projection matrix that matter.
float surface_distance(vec2 uv, vec4 k) {
	float d = textureLod(depth_tex, uv, 0.0).r;
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	d = d * 2.0 - 1.0;
#endif
	return -(k.x * d + k.y) / (k.z * d + k.w);
}

void fragment() {
	vec4 k = vec4(INV_PROJECTION_MATRIX[2].z, INV_PROJECTION_MATRIX[3].z, INV_PROJECTION_MATRIX[2].w, INV_PROJECTION_MATRIX[3].w);
	vec2 uv = SCREEN_UV;
	float full_px = max_radius;
	float here = surface_distance(uv, k);
	float coc = blur_on ? smoothstep(far_begin, far_end, here) : 0.0;
	bool sky = textureLod(depth_tex, uv, 0.0).r >= 0.99999;
	float haze = sky ? 0.0 : fog_max * (1.0 - exp(-here / fog_reach));
	vec3 light = to_light(textureLod(screen_tex, uv, 0.0).rgb);
	if (debug_view == 1) {
		light = mix(light, vec3(exposure, 0.0, 0.0), coc * 0.7);
	} else if (debug_view != 2) {
		float r_px = coc * full_px;
		if (r_px < 0.5 && haze < 0.002) {
			discard;
		}
		vec2 px = 1.0 / VIEWPORT_SIZE;
		float total = 1.0;
		if (r_px < 0.5) {
			r_px = 0.0; // the haze alone: no taps
		}
		// A golden-angle disc of taps, turned per pixel (interleaved gradient noise) so the few taps
		// read as fine grain rather than as copies of bright lights.
		float turn = 6.2831853 * fract(52.9829189 * fract(dot(FRAGCOORD.xy, vec2(0.06711056, 0.00583715))));
		for (int i = 0; i < (r_px > 0.0 ? TAPS : 0); i++) {
			float a = float(i) * 2.3999632 + turn;
			float dist = sqrt((float(i) + 0.5) / float(TAPS)) * r_px;
			vec2 tuv = uv + vec2(cos(a), sin(a)) * dist * px;
			// A tap counts only if its own blur reaches this pixel: the sharp player, and anything else
			// nearer than the far distance, never smear into the blurred background around them.
			float reach = smoothstep(far_begin, far_end, surface_distance(tuv, k)) * full_px;
			float w = clamp(reach - dist + 1.0, 0.0, 1.0);
			light += to_light(textureLod(screen_tex, tuv, 0.0).rgb) * w;
			total += w;
		}
		light /= total;
		light = mix(light, fog_light * exposure, haze);
	}
	ALBEDO = to_srgb(light / max(exposure, 1e-4));
	ALPHA = 1.0;
}
