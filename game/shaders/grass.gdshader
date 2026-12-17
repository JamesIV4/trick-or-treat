// Lawn grass blades: root-to-tip gradient tinted per lot (MultiMesh instance colour), wind sway,
// per-clump brightness variation, soft translucency so lantern light glows through the tips.
shader_type spatial;
render_mode cull_disabled, specular_disabled;

uniform vec3 root_tint : source_color = vec3(0.35, 0.5, 0.42);
uniform vec3 tip_tint : source_color = vec3(1.25, 1.2, 0.95);
uniform float wind_strength = 0.09;
// The browser build's stand-in for the kid's bucket lamp (toon.gdshader has the same; scripts/post_fx.gd).
global uniform vec4 player_lamp;
global uniform vec3 player_lamp_light;

varying float blade_h;
varying float shade;
varying vec3 lot_color;
varying vec3 blade_world;

vec3 lamp_light(vec3 c) {
	c = max(c, vec3(0.0));
	return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c));
}

vec3 lamp_srgb(vec3 c) {
	c = max(c, vec3(0.0));
	return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c));
}

void vertex() {
	blade_h = UV.y;
	vec3 origin = MODEL_MATRIX[3].xyz;
	float n = fract(sin(dot(origin.xz, vec2(12.9898, 78.233))) * 43758.5453);
	shade = 0.8 + 0.35 * n;
	lot_color = COLOR.rgb;
	float w = sin(TIME * 1.6 + origin.x * 0.35 + origin.z * 0.2) * 0.6 + sin(TIME * 2.7 + n * 6.0) * 0.4;
	VERTEX.x += w * wind_strength * blade_h * blade_h;
	VERTEX.z += cos(TIME * 1.3 + origin.z * 0.3) * wind_strength * 0.6 * blade_h * blade_h;
	blade_world = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
}

void fragment() {
	vec3 base = lot_color * shade;
	ALBEDO = base * mix(root_tint, tip_tint, blade_h);
	ROUGHNESS = 0.9;
	BACKLIGHT = vec3(0.35) * blade_h;
	AO = mix(0.55, 1.0, blade_h);
	AO_LIGHT_AFFECT = 0.5;
	// The stand-in bucket lamp (off unless scripts/post_fx.gd sets it): Lambert plus the blades' backlight.
	if (player_lamp.w > 0.0) {
		vec3 to_lamp = (VIEW_MATRIX * vec4(player_lamp.xyz - blade_world, 0.0)).xyz;
		float d = max(length(to_lamp), 0.0001);
		float ndl = dot(NORMAL, to_lamp / d);
		float nd = d / player_lamp.w;
		nd *= nd;
		nd = max(1.0 - nd * nd, 0.0);
		float lit = (max(ndl, 0.0) + max(-ndl, 0.0) * 0.35 * blade_h) * nd * nd / d;
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
		EMISSION = lamp_srgb(player_lamp_light * lit * lamp_light(ALBEDO)); // Compatibility reads both as sRGB
#else
		EMISSION = player_lamp_light * lit * ALBEDO;
#endif
	}
}
