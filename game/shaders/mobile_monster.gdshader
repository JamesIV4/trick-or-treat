// Rigid parts share one surface. UV carries palette coordinates, UV2 the
// part number and baked occlusion. Hidden parts collapse to a single point.
shader_type spatial;
render_mode cull_back, specular_disabled;

uniform vec4 pose_rows[96];
uniform sampler2D palette : source_color, filter_nearest;
uniform sampler2D palette_emit : source_color, filter_nearest;
uniform vec4 rim_color : source_color;
uniform vec4 body_flash = vec4(0.0);
uniform float emit_strength = 2.6;

void vertex() {
	int k = int(UV2.x + 0.5) * 3;
	vec4 x = pose_rows[k];
	vec4 y = pose_rows[k + 1];
	vec4 z = pose_rows[k + 2];
	vec4 p = vec4(VERTEX, 1.0);
	VERTEX = vec3(dot(x, p), dot(y, p), dot(z, p));
	vec3 n = vec3(dot(x.xyz, NORMAL), dot(y.xyz, NORMAL), dot(z.xyz, NORMAL));
	NORMAL = n * inversesqrt(max(0.000001, dot(n, n)));
}

void fragment() {
	vec3 tint = texture(palette, UV).rgb;
	float edge = 1.0 - clamp(dot(NORMAL, VIEW), 0.0, 1.0);
	float shade = mix(1.0, UV2.y, 0.85);
	ALBEDO = mix(tint, vec3(1.0), body_flash.a);
	AO = shade;
	AO_LIGHT_AFFECT = 0.35;
	EMISSION = texture(palette_emit, UV).rgb * emit_strength;
	EMISSION += rim_color.rgb * (0.25 * edge * edge * edge);
	EMISSION += body_flash.rgb * ((tint + 0.24) * shade + edge * edge) + body_flash.a * vec3(2.4, 2.3, 2.1);
}

void light() {
	float ramp = smoothstep(-0.2, 0.2, dot(NORMAL, LIGHT));
	DIFFUSE_LIGHT += LIGHT_COLOR * (ramp * ATTENUATION + vec3(0.07, 0.08, 0.12) * (1.0 - ramp)) / PI;
}
