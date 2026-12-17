// Deep-blue Halloween night: navy zenith, violet horizon glow, twinkling stars, a big storybook
// moon with halo and craters, and painterly cute-but-stormy cloud banks that drift slowly, catch
// silver light near the moon and sometimes slide across it.
shader_type sky;

uniform vec3 moon_dir = vec3(0.3, 0.4, -0.86);
uniform vec3 zenith : source_color = vec3(0.025, 0.04, 0.12);
uniform vec3 horizon : source_color = vec3(0.16, 0.14, 0.33);
uniform vec3 moon_color : source_color = vec3(1.0, 0.94, 0.76);
uniform float moon_size = 0.088; // angular radius, ~10 degrees across
uniform float cloud_cover = 0.5;
uniform vec3 cloud_dark : source_color = vec3(0.07, 0.08, 0.17);
uniform vec3 cloud_light : source_color = vec3(0.27, 0.27, 0.45);
uniform float lightning = 0.0;
// The browser build's sky (scripts/post_fx.gd turns this on there only). The browser picture is
// tone-matched to the desktop's lit and fogged town: a lower exposure, then the post shader's gamma,
// gain and saturation, then the player's default picture. That left the sky, which no fog touches,
// less than half as bright as the desktop's. With web_match on, the sky's colour is chosen so that
// after all of those steps it shows as the desktop's Filmic sky. Off (the desktop), nothing changes.
uniform bool web_match = false;
uniform float desktop_exposure = 1.0;
uniform float tone_white = 1.0;
uniform float tone_gamma = 1.0;
uniform float tone_gain = 1.0;
uniform float tone_saturation = 1.0;
uniform vec3 tone_lift = vec3(0.0);
uniform vec3 picture = vec3(1.0); // the player's default brightness, gamma and contrast in the browser
float hash(vec3 p) {
	p = fract(p * 0.3183099 + 0.1);
	p *= 17.0;
	return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}

float hash2(vec2 p) {
	return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

float vnoise(vec2 p) {
	vec2 i = floor(p);
	vec2 f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	float a = hash2(i), b = hash2(i + vec2(1, 0)), c = hash2(i + vec2(0, 1)), d = hash2(i + vec2(1, 1));
	return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

float fbm(vec2 p) {
	float v = 0.0, a = 0.5;
	for (int i = 0; i < 5; i++) {
		v += vnoise(p) * a;
		p = p * 2.03 + vec2(1.7, 9.2);
		a *= 0.5;
	}
	return v;
}

// Godot's Filmic tonemapper (drivers/*/shaders/tonemap*.glsl, white point w), as the desktop applies it.
const float FA = 0.88; // 0.22 * 2^2: the exposure bias of 2 is baked in, as Godot does
const float FB = 0.6;
const float FC = 0.1;
const float FD = 0.2;
const float FE = 0.01;
const float FF = 0.3;

vec3 filmic_curve(vec3 x) {
	return (x * (FA * x + FC * FB) + FD * FE) / (x * (FA * x + FB) + FD * FF) - FE / FF;
}

vec3 filmic(vec3 x, float w) {
	return filmic_curve(x) / filmic_curve(vec3(w)).x;
}

vec3 to_light(vec3 c) {
	c = max(c, vec3(0.0));
	return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c));
}

vec3 to_srgb(vec3 c) {
	c = max(c, vec3(0.0));
	return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c));
}

// The browser renderer's own response to a sky colour (Compatibility, WebGL 2), measured with the sky
// one grey at a time and the post shader's tone match off: the colour (RESPONSE_COLOR) that shows as
// each level of 255 (RESPONSE_SHOWN). Compatibility reads a sky shader's COLOR as sRGB, not as light,
// and crushes the darkest levels: below 0.06 everything is black. With it, eight sky and cloud colours
// (constant skies) came out within 2 of 255 of the desktop's. Measured at WEB_EXPOSURE 0.55 and
// WEB_GLOW 0.6 (post_fx.gd), 17 Dec 2026; measure again if those change.
const float RESPONSE_SHOWN[16] = {0.0, 3.0, 6.0, 8.0, 12.0, 17.3, 27.0, 42.3, 57.3, 71.3, 99.0, 127.0, 152.0, 192.0, 223.0, 255.0};
const float RESPONSE_COLOR[16] = {0.06, 0.07, 0.08, 0.09, 0.1, 0.12, 0.15, 0.2, 0.25, 0.3, 0.4, 0.5, 0.6, 0.8, 1.0, 1.3};

float web_sky_colour(float shown) {
	float s = clamp(shown, 0.0, 1.0) * 255.0;
	for (int i = 1; i < 16; i++) {
		if (s <= RESPONSE_SHOWN[i]) {
			return mix(RESPONSE_COLOR[i - 1], RESPONSE_COLOR[i], (s - RESPONSE_SHOWN[i - 1]) / (RESPONSE_SHOWN[i] - RESPONSE_SHOWN[i - 1]));
		}
	}
	return RESPONSE_COLOR[15];
}

// The sky colour that, through the browser's renderer, post tone match and default picture, shows as
// this light does on the desktop (exposure, Filmic, nothing after). Each step undone in reverse.
vec3 desktop_look(vec3 light) {
	vec3 shown = to_srgb(filmic(light * desktop_exposure, tone_white));
	// The default picture (post_fx.gdshader): out = b * ((in^(1/g) - 0.25) * k + 0.25).
	vec3 c = pow(max((shown / picture.x - 0.25) / picture.z + 0.25, vec3(0.0)), vec3(picture.y));
	// The tone match: out = mix(luma, lift + gain * in^gamma, saturation); the mix keeps the luma.
	float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
	c = l + (c - l) / tone_saturation;
	c = pow(max(c - tone_lift, vec3(0.0)) / tone_gain, vec3(1.0 / tone_gamma));
	return vec3(web_sky_colour(c.r), web_sky_colour(c.g), web_sky_colour(c.b));
}
void sky() {
	// Not in the reflection cubemap: the town's reflections were part of the browser's tone match (and
	// matching that too was measured to change nothing on the road).
	bool matched = web_match && !AT_CUBEMAP_PASS;
	// Compatibility hands source_color uniforms over as written (sRGB), not as light as Forward+ does:
	// for the match the sky is worked out in light, as on the desktop.
	vec3 c_horizon = matched ? to_light(horizon) : horizon;
	vec3 c_zenith = matched ? to_light(zenith) : zenith;
	vec3 c_moon = matched ? to_light(moon_color) : moon_color;
	vec3 c_cloud_dark = matched ? to_light(cloud_dark) : cloud_dark;
	vec3 c_cloud_light = matched ? to_light(cloud_light) : cloud_light;
	vec3 d = normalize(EYEDIR);
	float h = d.y;
	vec3 col = mix(c_horizon, c_zenith, smoothstep(-0.05, 0.65, h));
	col += vec3(0.10, 0.05, 0.13) * exp(-abs(h) * 8.0);
	if (h < 0.0) {
		col = mix(col, c_horizon * 0.6, smoothstep(0.0, -0.3, h));
	}
	// Stars.
	vec3 sd = d * 190.0;
	vec3 cell = floor(sd);
	float rnd = hash(cell);
	if (rnd > 0.996) {
		vec3 f = fract(sd) - 0.5;
		float s = smoothstep(0.28, 0.0, length(f));
		float tw = 0.55 + 0.45 * sin(TIME * (1.5 + rnd * 3.0) + rnd * 100.0);
		col += vec3(1.0, 0.95, 0.85) * s * tw * smoothstep(0.03, 0.3, h) * 1.4;
	}
	// Moon.
	vec3 md = normalize(moon_dir);
	float ang = acos(clamp(dot(d, md), -1.0, 1.0));
	float disc = smoothstep(moon_size, moon_size - 0.003, ang);
	vec3 tx = normalize(cross(md, vec3(0.0, 1.0, 0.0)));
	vec3 ty = cross(tx, md);
	vec3 pd = d - md * dot(d, md);
	vec2 uv = vec2(dot(pd, tx), dot(pd, ty)) / moon_size;
	float crat = 0.0;
	crat += smoothstep(0.24, 0.2, length(uv - vec2(-0.32, 0.22)));
	crat += smoothstep(0.17, 0.13, length(uv - vec2(0.36, -0.12)));
	crat += smoothstep(0.13, 0.1, length(uv - vec2(-0.06, -0.46)));
	crat += smoothstep(0.1, 0.075, length(uv - vec2(0.22, 0.48)));
	crat += smoothstep(0.08, 0.06, length(uv - vec2(-0.55, -0.2)));
	vec3 mc = c_moon * (1.0 - 0.16 * clamp(crat, 0.0, 1.0)) * (0.9 + 0.1 * uv.y);
	float outside = max(ang - moon_size, 0.0);
	float halo = exp(-outside * 7.0) * 0.32 + exp(-outside * 35.0) * 0.4;
	col += vec3(0.72, 0.74, 0.95) * halo * (1.0 - disc);
	col = mix(col, mc * 2.4, disc);
	// Painterly cloud banks (projected onto a dome, drifting).
	if (h > 0.0) {
		vec2 cuv = d.xz / (h + 0.18) * 0.9 + vec2(TIME * 0.006, TIME * 0.0025);
		float n = fbm(cuv * 1.1);
		float shape = smoothstep(1.0 - cloud_cover - 0.08, 1.0 - cloud_cover + 0.22, n);
		float body = fbm(cuv * 2.3 + 4.0);
		float moonward = pow(max(dot(d, md), 0.0), 18.0);
		vec3 ccol = mix(c_cloud_dark, c_cloud_light, body * 0.9);
		// Silver lining toward the moon on the cloud edges.
		float edge = shape * (1.0 - shape) * 4.0;
		ccol += vec3(0.75, 0.78, 1.0) * (edge * 0.55 + 0.25) * moonward * 1.6;
		ccol += vec3(0.55, 0.45, 0.95) * lightning * (0.4 + body);
		float fade = smoothstep(0.02, 0.2, h);
		float alpha = shape * fade * (1.0 - disc * 0.55);
		col = mix(col, ccol, alpha);
	}
	if (matched) {
		col = desktop_look(col);
	}
	COLOR = col;
}
