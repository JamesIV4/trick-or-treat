// Wispy purple magic smoke guiding the player to the houses. The mesh stores the trail centreline:
// VERTEX = centre point, TANGENT = path direction, NORMAL = a perpendicular, UV.x = distance along
// the path (m), UV.y = ribbon side (0/1), UV2.x = sheet index (0..2), UV2.y = fraction along the
// path (end fades). Three narrow camera-facing sheets drift around the centreline in a slow swirl;
// layered scrolling noise carves them into soft flowing wisps. pulse_m is the crest distance from the launch point.
shader_type spatial;
render_mode blend_mix, unshaded, cull_disabled, depth_draw_never, shadows_disabled, fog_disabled;

uniform float thickness = 0.53; // half-width of the widest sheet (m)
uniform float swirl = 0.105;
uniform float opacity = 0.6;
uniform float glow = 1.4;
uniform vec3 deep_purple : source_color = vec3(0.36, 0.14, 0.72);
uniform vec3 lilac : source_color = vec3(0.78, 0.55, 1.0);
uniform float pulse_m = -2.0;
uniform sampler2D depth_tex : hint_depth_texture, filter_linear;

varying float side;
varying float u;
varying float sheet;
varying float frac;
varying float near_fade;

// Sine-free hash (Hoskins): stays smooth for the large inputs a long path and a long session give
// (sin-based hashes lose precision there and show up as blocky cells).
float hash2(vec2 p) {
	vec3 p3 = fract(vec3(p.xyx) * 0.1031);
	p3 += dot(p3, p3.yzx + 33.33);
	return fract((p3.x + p3.y) * p3.z);
}

float vnoise(vec2 p) {
	vec2 i = floor(p);
	vec2 f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(hash2(i), hash2(i + vec2(1, 0)), f.x), mix(hash2(i + vec2(0, 1)), hash2(i + vec2(1, 1)), f.x), f.y);
}

float fbm(vec2 p) {
	float v = 0.0, a = 0.5;
	for (int i = 0; i < 4; i++) {
		v += vnoise(p) * a;
		p = p * 2.07 + vec2(3.1, 1.7);
		a *= 0.5;
	}
	return v;
}

void vertex() {
	u = UV.x;
	side = UV.y * 2.0 - 1.0;
	sheet = UV2.x;
	frac = UV2.y;
	vec3 T = normalize(TANGENT);
	vec3 N = normalize(NORMAL);
	vec3 B = normalize(cross(T, N));
	// Each sheet circles the centreline slowly, so the smoke seems to roll as it flows.
	float th = u * 1.22 + sheet * 2.094 - TIME * (1.1 + sheet * 0.12);
	vec3 c = VERTEX + (N * cos(th) + B * sin(th)) * swirl * (0.6 + 0.4 * sheet);
	c.y += sin(u * 0.85 - TIME * 1.1 + sheet) * 0.08;
	float half_width = thickness * (0.45 + 0.28 * sheet);
	vec3 world_c = (MODEL_MATRIX * vec4(c, 1.0)).xyz;
	vec3 view = normalize(CAMERA_POSITION_WORLD - world_c);
	vec3 tw = normalize((MODEL_MATRIX * vec4(T, 0.0)).xyz);
	vec3 sidev = normalize(cross(view, tw));
	near_fade = smoothstep(2.5, 9.0, distance(CAMERA_POSITION_WORLD, world_c));
	VERTEX = (inverse(MODEL_MATRIX) * vec4(world_c + sidev * side * half_width, 1.0)).xyz;
}

void fragment() {
	float x = side;
	float time = mod(TIME, 600.0);
	// Big slow billows plus finer curls, both flowing toward the destination.
	float billow = fbm(vec2(u * 0.4 - time * 0.32, x * 1.4 + sheet * 4.3 + time * 0.04));
	float curl = fbm(vec2(u * 0.9 - time * 0.6, x * 2.2 - time * 0.12 + sheet * 1.9));
	// Falls all the way to zero at the sheet's edges (no hard border).
	float edge = 1.0 - x * x;
	float across = exp(-x * x * 2.8) * edge * edge;
	float dens = smoothstep(0.28, 0.98, billow * 0.75 + curl * 0.4) * across;
	dens *= dens * (3.0 - 2.0 * dens); // extra-soft falloff into the night
	// A bright leading curl with a much longer, softer lavender wake.
	float behind = pulse_m - u;
	float crest = exp(-behind * behind * 1.4);
	float wake = smoothstep(-0.9, 0.2, behind) * (1.0 - smoothstep(0.3, 11.0, behind));
	float ends = smoothstep(0.0, 0.55, u) * (1.0 - smoothstep(0.96, 1.0, frac));
	// Soft intersection: fade out where a sheet dips into the ground or a wall, instead of a hard line.
	float scene_depth = texture(depth_tex, SCREEN_UV).r;
	#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	scene_depth = scene_depth * 2.0 - 1.0;
	#endif
	vec4 sv = INV_PROJECTION_MATRIX * vec4(SCREEN_UV * 2.0 - 1.0, scene_depth, 1.0);
	float soft = smoothstep(0.0, 0.7, (-sv.z / sv.w) - (-VERTEX.z));
	// Thin curling filaments show through the translucent cloud.
	float strand = x - 0.32 * sin(u * 2.3 - time * 2.7 + sheet * 2.1) - 0.38 * (curl - 0.5);
	float silk = exp(-strand * strand * 65.0) * edge * edge;
	float mist = (0.12 * across + dens * 0.83 + silk * (0.18 + billow * 0.42)) * wake;
	float core = crest * (0.42 * across + 0.52 * silk);
	// Scattered pinpricks drift outwards and wink out in the wake.
	float drift = u - time * 1.65;
	float seed = hash2(vec2(floor(drift), sheet));
	vec2 offset = vec2(fract(drift) - 0.5, x - (seed - 0.5) * 1.38) * vec2(1.0, 0.4);
	float sparkle = exp(-dot(offset, offset) * 1600.0) * wake * edge;
	sparkle *= smoothstep(0.15, 0.95, sin(time * 5.0 + seed * 39.0));
	float a = (mist + core + sparkle) * opacity * (1.0 - sheet * 0.2) * ends * near_fade * soft;
	ALBEDO = mix(deep_purple, lilac, clamp(curl * 1.2 * across + silk * 0.6, 0.0, 1.0)) * glow;
	ALBEDO = mix(ALBEDO, vec3(1.45, 1.1, 2.1), crest * across) + vec3(2.8, 2.45, 3.0) * sparkle;
	ALPHA = clamp(a, 0.0, 1.0);
}
