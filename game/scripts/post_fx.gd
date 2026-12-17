extends Node
## Post-processing ported from the OpenXcom-Extended-3D battlescape's shipped render preset
## ("Latest 2", oxp/debug/shipped_render_defaults.gd): the depth-only small-radius AO compositor pass
## (contact_fx.gd) and the sharpen + vignette post shader (no film grain). The environment values
## (Filmic tonemap, glow levels, SSAO, SSIL) live in main.tscn; quality settings in project.godot.

const ContactFx := preload("res://scripts/contact_fx.gd")

const SHARPEN := 0.27
const VIGNETTE := 0.5
const VIGNETTE_RADIUS := 1.0
const VIGNETTE_SOFT := 0.45
const DEPTH_AO_RADIUS := 0.46
const DEPTH_AO_INTENSITY := 0.77
## The browser build draws with the Compatibility renderer (WebGL 2), and its picture came out far
## brighter than the desktop's (Forward+): mean luminance 0.44 against 0.25 over desktop and browser
## captures of seeds 101-104 (play and overview), 16 Dec 2026. So the exposure is scaled by WEB_EXPOSURE
## (before the Filmic curve, so highlights still roll off), the glow by WEB_GLOW, and the post shader maps
## out = lift + WEB_GAIN * in^WEB_GAMMA, then WEB_SATURATION. A grey lift matched the desktop's haze
## (its volumetric fog) exactly but read as low contrast, so there is none: the browser keeps deeper
## blacks. Now mean 0.27, RMS contrast 0.17 (desktop 0.25 and 0.12; before, 0.44 and 0.21).
## A browser capture run can try other values: -- --web-tone=exposure,gamma,gain,saturation,glow,lift,emit
const WEB_EXPOSURE := 0.55
const WEB_GAMMA := 1.3
const WEB_GAIN := 1.05
const WEB_SATURATION := 0.88
const WEB_GLOW := 0.6
const WEB_LIFT := 0.0
## Lit windows, lanterns and other emissive toon surfaces: their strength (toon.gdshader emit_strength)
## is scaled by WEB_EMIT in the browser, where they burned out to white with a wide bloom. With the glow
## at WEB_GLOW, house close-ups (seeds 101-102, lots 3 and 5) have as many pixels above 0.8 as the
## desktop's (1.0%; 1.7% before) and the windows keep their colour.
const WEB_EMIT := 0.45
const TOON := preload("res://materials/toon.tres")

var contact_fx: CompositorEffect
var _sun: DirectionalLight3D
var _rect: ColorRect
var _effects_on := true
var _picture_on := false


func _ready() -> void:
	var env := get_parent().get_node_or_null("WorldEnvironment") as WorldEnvironment
	_sun = get_parent().get_node_or_null("Moon") as DirectionalLight3D
	if env and RenderingServer.get_current_rendering_method() == "forward_plus":
		contact_fx = ContactFx.new()
		contact_fx.set("ao_on", true)
		contact_fx.set("ao_radius", DEPTH_AO_RADIUS)
		contact_fx.set("ao_intensity", DEPTH_AO_INTENSITY)
		contact_fx.set("cs_on", false)
		contact_fx.set("half_res", false)
		var comp := Compositor.new()
		comp.compositor_effects = [contact_fx]
		env.compositor = comp
	# Above the 3D view, under the HUD (layer 1).
	var layer := CanvasLayer.new()
	layer.layer = 0
	add_child(layer)
	var rect := ColorRect.new()
	_rect = rect
	rect.set_anchors_preset(Control.PRESET_FULL_RECT)
	rect.mouse_filter = Control.MOUSE_FILTER_IGNORE
	var mat := ShaderMaterial.new()
	mat.shader = preload("res://shaders/post_fx.gdshader")
	mat.set_shader_parameter("sharpen", SHARPEN)
	mat.set_shader_parameter("vignette_strength", VIGNETTE)
	mat.set_shader_parameter("vignette_radius", VIGNETTE_RADIUS)
	mat.set_shader_parameter("vignette_softness", VIGNETTE_SOFT)
	mat.set_shader_parameter("vignette_color", Color(0, 0, 0))
	if OS.has_feature("web"):
		var tone := [WEB_EXPOSURE, WEB_GAMMA, WEB_GAIN, WEB_SATURATION, WEB_GLOW, WEB_LIFT, WEB_EMIT]
		for arg in OS.get_cmdline_user_args():
			if arg.begins_with("--web-tone="):
				var parts := arg.trim_prefix("--web-tone=").split(",")
				for i in mini(parts.size(), tone.size()):
					tone[i] = parts[i].to_float()
		mat.set_shader_parameter("tone_gamma", tone[1])
		mat.set_shader_parameter("tone_gain", tone[2])
		mat.set_shader_parameter("tone_saturation", tone[3])
		# A lift, if any, is tinted like the desktop's volumetric fog (its albedo, at the same luminance).
		mat.set_shader_parameter("tone_lift", Vector3(0.90, 0.99, 1.38) * tone[5])
		# The toon material is one resource shared by everything that uses it; scaled from its own value
		# (kept on it) so a second scene load does not compound.
		var toon := TOON as ShaderMaterial
		if toon:
			if not toon.has_meta("desktop_emit"):
				var own: Variant = toon.get_shader_parameter("emit_strength")
				toon.set_meta("desktop_emit", 2.6 if own == null else float(own)) # null: toon.gdshader's default
			toon.set_shader_parameter("emit_strength", float(toon.get_meta("desktop_emit")) * tone[6])
		if env and env.environment:
			# From the scene's own values, kept on the resource: main.tscn's Environment is shared by
			# every instance of the scene, so scaling it again on a reload would compound.
			var e := env.environment
			if not e.has_meta("desktop_exposure"):
				e.set_meta("desktop_exposure", e.tonemap_exposure)
				e.set_meta("desktop_glow", e.glow_intensity)
			e.tonemap_exposure = float(e.get_meta("desktop_exposure")) * tone[0]
			e.glow_intensity = float(e.get_meta("desktop_glow")) * tone[4]
			# SSAO tuned for Forward+ (intensity 16) blackened everything in WebGL: off in the browser
			# (settings.gd keeps it off and leaves it out of the Options).
			env.environment.ssao_enabled = false
	rect.material = mat
	layer.add_child(rect)
	# Quality settings from the preset that are server-side (SSAO Ultra at full resolution).
	RenderingServer.environment_set_ssao_quality(RenderingServer.ENV_SSAO_QUALITY_ULTRA, false,
		float(ProjectSettings.get_setting("rendering/environment/ssao/adaptive_target", 0.5)),
		int(ProjectSettings.get_setting("rendering/environment/ssao/blur_passes", 2)),
		float(ProjectSettings.get_setting("rendering/environment/ssao/fadeout_from", 50.0)),
		float(ProjectSettings.get_setting("rendering/environment/ssao/fadeout_to", 300.0)))


## Graphics options (scripts/settings.gd): the depth AO pass, sharpen and vignette on or off.
func set_effects(contact_ao: bool, sharpen: bool, vignette: bool) -> void:
	if contact_fx:
		contact_fx.enabled = contact_ao
	if _rect:
		var mat := _rect.material as ShaderMaterial
		mat.set_shader_parameter("sharpen", SHARPEN if sharpen else 0.0)
		mat.set_shader_parameter("vignette_strength", VIGNETTE if vignette else 0.0)
		_effects_on = sharpen or vignette
		_update_visible()


## Display options (scripts/settings.gd): brightness, gamma and contrast, the post shader's last step.
func set_picture(brightness: float, gamma: float, contrast: float) -> void:
	if _rect:
		var mat := _rect.material as ShaderMaterial
		mat.set_shader_parameter("user_brightness", brightness)
		mat.set_shader_parameter("user_gamma", maxf(gamma, 0.05))
		mat.set_shader_parameter("user_contrast", contrast)
		_picture_on = not (is_equal_approx(brightness, 1.0) and is_equal_approx(gamma, 1.0) and is_equal_approx(contrast, 1.0))
		_update_visible()


# The pass runs while anything in it does: sharpen, vignette, the player's picture or the browser's tone match.
func _update_visible() -> void:
	_rect.visible = _effects_on or _picture_on or OS.has_feature("web")


func _process(_delta: float) -> void:
	if contact_fx and _sun:
		contact_fx.set("sun_dir", _sun.global_transform.basis.z)
