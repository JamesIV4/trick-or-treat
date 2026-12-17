// Post effects Godot 4 has no built-in for, ported from the OpenXcom-Extended-3D battlescape
// (oxp/debug/post_fx.gdshader): sharpen and vignette on the 3D image only (a canvas layer above the
// 3D view, under the HUD), plus a tiny dither against 8-bit banding. No film grain.
shader_type canvas_item;

uniform sampler2D screen_tex : hint_screen_texture, filter_linear;
uniform float sharpen = 0.0;
uniform float vignette_strength = 0.0;
uniform float vignette_radius = 0.85;
uniform float vignette_softness = 0.45;
uniform vec4 vignette_color : source_color = vec4(0.0, 0.0, 0.0, 1.0);
// The browser build's tone match (scripts/post_fx.gd WEB_*): out = lift + gain * in^gamma, then the
// saturation. Identity (0, 1, 1, 1) everywhere else.
uniform float tone_gamma = 1.0;
uniform float tone_gain = 1.0;
uniform float tone_saturation = 1.0;
uniform vec3 tone_lift = vec3(0.0); // a haze in the fog's colour, as the desktop's volumetric fog gives
// The player's Display options (scripts/settings.gd): out = brightness * ((in^(1/gamma) - 0.25) * contrast + 0.25).
// Contrast turns about 0.25, the middle of this night's picture, so it changes contrast more than brightness.
uniform float user_gamma = 1.0;
uniform float user_contrast = 1.0;
uniform float user_brightness = 1.0;
// The browser build's FXAA (scripts/post_fx.gd set_fxaa; Godot's own needs Forward+ or Mobile): nine
// taps, in the spirit of Lottes' FXAA 3.11 "console" path. Edges are found from the luma of the four
// diagonal neighbours and blurred along their own direction, at most FXAA_SPAN pixels.
uniform bool fxaa = false;
const float FXAA_SPAN = 8.0;
const float FXAA_REDUCE_MUL = 1.0 / 8.0;
const float FXAA_REDUCE_MIN = 1.0 / 128.0;

vec3 fxaa_at(vec2 uv, vec2 px) {
	const vec3 LUMA = vec3(0.299, 0.587, 0.114);
	vec3 m = texture(screen_tex, uv).rgb;
	float l_nw = dot(texture(screen_tex, uv + vec2(-1.0, -1.0) * px).rgb, LUMA);
	float l_ne = dot(texture(screen_tex, uv + vec2(1.0, -1.0) * px).rgb, LUMA);
	float l_sw = dot(texture(screen_tex, uv + vec2(-1.0, 1.0) * px).rgb, LUMA);
	float l_se = dot(texture(screen_tex, uv + vec2(1.0, 1.0) * px).rgb, LUMA);
	float l_m = dot(m, LUMA);
	float l_min = min(l_m, min(min(l_nw, l_ne), min(l_sw, l_se)));
	float l_max = max(l_m, max(max(l_nw, l_ne), max(l_sw, l_se)));
	vec2 dir = vec2(-((l_nw + l_ne) - (l_sw + l_se)), (l_nw + l_sw) - (l_ne + l_se));
	float reduce = max((l_nw + l_ne + l_sw + l_se) * 0.25 * FXAA_REDUCE_MUL, FXAA_REDUCE_MIN);
	dir = clamp(dir / (min(abs(dir.x), abs(dir.y)) + reduce), vec2(-FXAA_SPAN), vec2(FXAA_SPAN)) * px;
	vec3 a = 0.5 * (texture(screen_tex, uv + dir * (1.0 / 3.0 - 0.5)).rgb + texture(screen_tex, uv + dir * (2.0 / 3.0 - 0.5)).rgb);
	vec3 b = a * 0.5 + 0.25 * (texture(screen_tex, uv - dir * 0.5).rgb + texture(screen_tex, uv + dir * 0.5).rgb);
	float l_b = dot(b, LUMA);
	return (l_b < l_min || l_b > l_max) ? a : b;
}

void fragment() {
	vec2 uv = SCREEN_UV;
	vec3 c = fxaa ? fxaa_at(uv, SCREEN_PIXEL_SIZE) : texture(screen_tex, uv).rgb;
	if (sharpen > 0.0) {
		vec2 px = SCREEN_PIXEL_SIZE;
		vec3 blur = (texture(screen_tex, uv + vec2(px.x, 0.0)).rgb + texture(screen_tex, uv - vec2(px.x, 0.0)).rgb
			+ texture(screen_tex, uv + vec2(0.0, px.y)).rgb + texture(screen_tex, uv - vec2(0.0, px.y)).rgb) * 0.25;
		c += (c - blur) * sharpen;
	}
	if (tone_gamma != 1.0 || tone_gain != 1.0 || tone_saturation != 1.0 || tone_lift != vec3(0.0)) {
		c = tone_lift + tone_gain * pow(max(c, vec3(0.0)), vec3(tone_gamma));
		float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
		c = mix(vec3(l), c, tone_saturation);
	}
	if (user_gamma != 1.0 || user_contrast != 1.0 || user_brightness != 1.0) {
		c = pow(max(c, vec3(0.0)), vec3(1.0 / user_gamma));
		c = max((c - 0.25) * user_contrast + 0.25, vec3(0.0)) * user_brightness;
	}
	if (vignette_strength > 0.0) {
		float aspect = SCREEN_PIXEL_SIZE.y / SCREEN_PIXEL_SIZE.x;
		vec2 d = (uv - 0.5) * vec2(aspect, 1.0);
		float r = length(d) / length(vec2(0.5 * aspect, 0.5)); // 1 in the corners
		float inside = 1.0 - smoothstep(vignette_radius - vignette_softness, vignette_radius, r);
		c = mix(vignette_color.rgb, c, mix(1.0, inside, vignette_strength));
	}
	// Anti-banding dither, about +-0.5 of an 8-bit step (interleaved gradient noise, Jimenez 2014).
	float ign = fract(52.9829189 * fract(dot(FRAGCOORD.xy, vec2(0.06711056, 0.00583715))));
	c += (ign - 0.5) / 255.0;
	COLOR = vec4(c, 1.0);
}
