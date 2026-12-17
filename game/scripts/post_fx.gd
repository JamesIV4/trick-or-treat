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
## A browser capture run can try other values: -- --web-tone=exposure,gamma,gain,saturation,glow,lift,emit,sky
## (sky 0 leaves the sky to the tone match too; see sky.gdshader web_match).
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
## The sky (sky.gdshader web_match) is shown as on the desktop: no fog touches it there, so the tone
## match above (made for the fogged town) is undone for it, along with the default Display picture
## (settings.gd WEB_DEFAULTS) and the browser renderer's own measured response. The top of the play
## view (seeds 101-104, default picture) was (34, 26, 74) in the browser against (82, 63, 127) on the
## desktop; now about (86, 62, 124).
## The road's colour (toon.gdshader road_tint, on the asphalt layer only): the user asked for the
## desktop's lavender (17 Dec 2026). Road pixels, default picture, seeds 101-103, as shares of their
## luma (R, G, B): desktop (0.92, 0.95, 1.77), browser (0.84, 0.96, 1.91); with this tint (0.93, 0.95,
## 1.75), at the same brightness. -- --web-road=r,g,b tries another.
const WEB_ROAD_TINT := Vector3(1.08, 0.99, 0.92)
const ASPHALT_LAYER := 9 # native/src/mesh/materials.gen.h mat::ASPHALT
const TOON := preload("res://materials/toon.tres")
## The browser's depth of field (shaders/web_dof.gdshader; Compatibility has none of its own): the
## radius in pixels of the full far blur at the lens's blur amount of 0.06 (main.tscn's ToyLens);
## other amounts scale it. In pixels, not a share of the screen, as the desktop's is: fitted blur
## discs on desktop captures had a median of 4.5 px at both 900p and 1440p, and this gives the same.
## -- --web-dof=radius[,debug] tries another value.
const WEB_DOF_RADIUS := 6.75
const WEB_DOF_AMOUNT := 0.06
## The browser's stand-in for the desktop's volumetric fog (web_dof.gdshader's haze; the Options'
## Volumetric fog row): the haze's colour as light before the exposure, its reach (m) and its most.
## The desktop's fog, measured by turning it off (seeds 101 and 104, play view): it takes 4-5% of the
## contrast near the kid, 8-10% in the middle distance and 12-14% far off, and shifts the far distance
## blue (R -5, G -2, B +12 of 255). These values give the same contrast cuts band by band and, far off,
## the same shift; nearer it is a few levels bluer. -- --web-fog=reach,most[,r,g,b] tries others.
const WEB_FOG_LIGHT := Vector3(0.03, 0.049, 0.28)
const WEB_FOG := Vector2(25.0, 0.26)

var contact_fx: CompositorEffect
var _sun: DirectionalLight3D
var _env: WorldEnvironment
var _rect: ColorRect
var _effects_on := true
var _picture_on := false
var _dof: MeshInstance3D
var _dof_radius := WEB_DOF_RADIUS
var _web_lamp_on := true # -- --web-lamp=0 keeps the real bucket light instead (to compare)
var _fog_on := false
var _lamp: OmniLight3D
var _lamp_scan := 0.0


func _ready() -> void:
	var env := get_parent().get_node_or_null("WorldEnvironment") as WorldEnvironment
	_env = env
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
		var tone := [WEB_EXPOSURE, WEB_GAMMA, WEB_GAIN, WEB_SATURATION, WEB_GLOW, WEB_LIFT, WEB_EMIT, 1.0]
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
			var road := WEB_ROAD_TINT
			for arg in OS.get_cmdline_user_args():
				if arg.begins_with("--web-road="):
					var v := arg.trim_prefix("--web-road=").split(",")
					if v.size() == 3:
						road = Vector3(v[0].to_float(), v[1].to_float(), v[2].to_float())
			toon.set_shader_parameter("road_tint_layer", ASPHALT_LAYER)
			toon.set_shader_parameter("road_tint", road)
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
			# The sky shows as on the desktop (sky.gdshader web_match): no fog touches it there, so the
			# tone match above, made for the fogged town, only darkened it.
			var sky_mat: ShaderMaterial = null
			if e.sky:
				sky_mat = e.sky.sky_material as ShaderMaterial
			if sky_mat:
				var pic: Dictionary = Settings.WEB_DEFAULTS["display"]
				sky_mat.set_shader_parameter("web_match", tone[7] > 0.0)
				sky_mat.set_shader_parameter("desktop_exposure", float(e.get_meta("desktop_exposure")))
				sky_mat.set_shader_parameter("tone_white", e.tonemap_white)
				sky_mat.set_shader_parameter("tone_gamma", tone[1])
				sky_mat.set_shader_parameter("tone_gain", tone[2])
				sky_mat.set_shader_parameter("tone_saturation", tone[3])
				sky_mat.set_shader_parameter("tone_lift", Vector3(0.90, 0.99, 1.38) * tone[5])
				sky_mat.set_shader_parameter("picture", Vector3(float(pic["brightness"]), float(pic["gamma"]), float(pic["contrast"])))
		_web_lamp_on = not ("--web-lamp=0" in OS.get_cmdline_user_args())
		if "--web-fxaa" in OS.get_cmdline_user_args(): # capture runs skip the Options: FXAA on anyway
			mat.set_shader_parameter("fxaa", true)
		# Paused menus (the pause menu's Options, photo mode) still change the lens: keep following it.
		process_mode = Node.PROCESS_MODE_ALWAYS
		_add_web_dof()
		for arg in OS.get_cmdline_user_args():
			if arg.begins_with("--web-fog="): # capture runs skip the Options: the haze on anyway
				set_web_fog(true)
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


## The browser's Volumetric fog option (scripts/settings.gd): the depth pass's haze on or off.
func set_web_fog(on: bool) -> void:
	_fog_on = on and _dof != null
	if _dof:
		var fog := WEB_FOG
		var light := WEB_FOG_LIGHT
		for arg in OS.get_cmdline_user_args():
			if arg.begins_with("--web-fog="):
				var v := arg.trim_prefix("--web-fog=").split(",")
				if v.size() >= 2:
					fog = Vector2(v[0].to_float(), v[1].to_float())
				if v.size() == 5:
					light = Vector3(v[2].to_float(), v[3].to_float(), v[4].to_float())
		var mat := _dof.material_override as ShaderMaterial
		mat.set_shader_parameter("fog_light", light)
		mat.set_shader_parameter("fog_reach", fog.x)
		mat.set_shader_parameter("fog_max", fog.y if _fog_on else 0.0)


## The browser's anti-aliasing option FXAA (scripts/settings.gd): a pass at the start of the post shader.
func set_fxaa(on: bool) -> void:
	if _rect:
		(_rect.material as ShaderMaterial).set_shader_parameter("fxaa", on)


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
	if _dof:
		_update_web_dof()
		if _web_lamp_on:
			_update_web_lamp(_delta)


# The kid's bucket lamp in a browser: Compatibility lights each object with at most 8 lights, and among a
# town's porch lights and street lamps the kid's own light dropped out of the road and lawns. The real
# light is switched off there and toon.gdshader / grass.gdshader draw the same light themselves from
# these shader globals (its position, range, colour and energy, which follow the bucket's fill).
func _update_web_lamp(delta: float) -> void:
	_lamp_scan -= delta
	if not is_instance_valid(_lamp) or _lamp_scan <= 0.0:
		_lamp_scan = 0.5 # a costume change makes a new light
		var player := get_parent().get_node_or_null("Player")
		var found: Array[Node] = []
		if player:
			found = player.find_children("*", "OmniLight3D", true, false)
		_lamp = null
		for n in found:
			var o := n as OmniLight3D
			o.visible = false
			_lamp = o # the newest one is the live one
	var on := _lamp != null and (_lamp.get_parent() as Node3D) != null and (_lamp.get_parent() as Node3D).is_visible_in_tree()
	if on:
		var p := _lamp.global_position
		var c := _lamp.light_color.srgb_to_linear() * _lamp.light_energy
		RenderingServer.global_shader_parameter_set("player_lamp", Vector4(p.x, p.y, p.z, _lamp.omni_range))
		RenderingServer.global_shader_parameter_set("player_lamp_light", Vector3(c.r, c.g, c.b))
	else:
		RenderingServer.global_shader_parameter_set("player_lamp", Vector4.ZERO)


# A full-screen quad, drawn first among the transparent things (they stay sharp on top of it). Its
# shader pins it to the screen, so it is never culled wherever it sits.
func _add_web_dof() -> void:
	var debug := 0
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--web-dof="):
			var parts := arg.trim_prefix("--web-dof=").split(",")
			_dof_radius = parts[0].to_float()
			if parts.size() > 1:
				debug = parts[1].to_int()
	var quad := QuadMesh.new()
	quad.size = Vector2(2.0, 2.0)
	var mat := ShaderMaterial.new()
	mat.shader = preload("res://shaders/web_dof.gdshader")
	mat.render_priority = Material.RENDER_PRIORITY_MIN
	mat.set_shader_parameter("debug_view", debug)
	_dof = MeshInstance3D.new()
	_dof.name = "WebDepthOfField"
	_dof.mesh = quad
	_dof.material_override = mat
	_dof.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	_dof.custom_aabb = AABB(Vector3(-1e5, -1e5, -1e5), Vector3(2e5, 2e5, 2e5))
	_dof.visible = false
	add_child(_dof)


# Follows whatever lens is live, as Forward+ would: the camera's own, else the environment's. The
# Options toggle (settings.gd), the cinematics and the close-ups all change or drop that lens.
func _update_web_dof() -> void:
	var lens: CameraAttributesPractical = null
	var cam := get_viewport().get_camera_3d()
	if cam and cam.attributes:
		lens = cam.attributes as CameraAttributesPractical
	elif _env:
		lens = _env.camera_attributes as CameraAttributesPractical
	var on := lens != null and lens.dof_blur_far_enabled and lens.dof_blur_amount > 0.0
	# The same pass draws the stand-in volumetric fog (set_web_fog): it runs while either is on.
	_dof.visible = on or _fog_on
	var env := _env.environment if _env else null
	if env:
		# With the glow off in the Options, neutral adjustments keep the environment's effects in the
		# post pass: the blur's write-back is exact only there (web_dof.gdshader). Tied to the glow
		# alone, so the picture does not shift when the lens comes and goes.
		var hold := not env.glow_enabled
		if env.adjustment_enabled != hold:
			env.adjustment_enabled = hold
			env.adjustment_brightness = 1.0
			env.adjustment_contrast = 1.0
			env.adjustment_saturation = 1.0
			env.adjustment_color_correction = null
	var mat := _dof.material_override as ShaderMaterial
	mat.set_shader_parameter("blur_on", on)
	mat.set_shader_parameter("exposure", env.tonemap_exposure if env else 1.0)
	if on:
		var begin := lens.dof_blur_far_distance
		# A negative transition is Forward+'s physical falloff; one far distance more stands in for it.
		var span := lens.dof_blur_far_transition if lens.dof_blur_far_transition > 0.0 else maxf(begin, 1.0)
		mat.set_shader_parameter("far_begin", begin)
		mat.set_shader_parameter("far_end", begin + span)
		mat.set_shader_parameter("max_radius", _dof_radius * lens.dof_blur_amount / WEB_DOF_AMOUNT)
