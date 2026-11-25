extends CanvasLayer
## Minimal, toggleable HUD: candy carried, the current area's infestation status, area banners,
## toasts and callouts, a hurt flash, the candy shop and the travel-gate menu, a controls hint and
## an F3 debug panel.

signal purchase(id: String)
signal start_mode(mode: int)
signal pause_choice(choice: String)
signal shop_tab(dir: int)
signal travel(index: int)
signal menu_closed
signal helper_pick(id: String) # Defend Town Hall's Helpers panel: hire (or unlock) this costume kid
signal defend_start(choice: String, difficulty: int) # Defend Town Hall's menu card: "new", "endless" or "continue"
signal defend_choice(id: String) # Defend Town Hall's results: endless, retry_wave, retry_night, new_night, main_menu

const NAVY := Color(0.07, 0.08, 0.2, 0.78)
const ORANGE := Color(1.0, 0.62, 0.25)
const CREAM := Color(1.0, 0.93, 0.8)
const TEAL := Color(0.45, 1.0, 0.85)
const DEFEND_GOLD := Color(1.0, 0.8, 0.38) # Defend Town Hall's accent
const CALLOUT_COLORS := [Color(1.0, 0.6, 0.85), Color(1.0, 0.78, 0.35), Color(0.55, 1.0, 0.8),
	Color(0.75, 0.6, 1.0), Color(1.0, 0.5, 0.45), Color(1.0, 0.9, 0.35), Color(0.6, 0.85, 1.0)]

var _root: Control
var _candy: Label
var _candy_panel: PanelContainer
var _combo: Label
var _combo_n := 0
var _area_name: Label
var _area_line: Label
var _area_houses: Label
var _area_candy: Label
var _area_panel: PanelContainer
var _toast: Label
var _toast_panel: PanelContainer
var _toast_t := 0.0
var _hint: Label
var _hint_t := 10.0
var _debug: Label
var _callout: Label
var _callout_tw: Tween
var _banner: Label
var _banner_sub: Label
var _hurt: ColorRect
var _fade: ColorRect
var _menu: Control # a PanelContainer, or the full-screen title screen
var _menu_dim: ColorRect # the backdrop behind a menu panel
var _menu_opened_frame := -1
var _menu_kind := ""
var _preview_pivot: Node3D
var _last_value := 0
var _seed := 0
var _prompt_nodes := [] # [Control, template or Callable]: texts that name keys or buttons
var _toast_template := ""
# Defend Town Hall (set_defend): wave, monsters left, the hall's bar and the setup line, where the area panel is.
var _defend_on := false
var _defend_panel: PanelContainer
var _defend_wave: Label
var _defend_left: Label
var _defend_bar: Control
var _defend_fill: ColorRect
var _defend_hall: Label
var _defend_line: Label
var _defend_template := ""
var _defend_kit: Label
var _defend_build := false # build mode is on: H turns the ghost, not the HUD
var _defend_hp := -1.0
var _shop_hint: Label
# The controls line and the candy counter's shop hint: Defend Town Hall has its own buttons (no car, no shop).
const MAIN_HINT := "Move {move}   Jump {jump} (again: flap, hold: glide)   Fire {attack}   Spin {spin}   Roll, pound {roll}   Ledge: push in or {jump} to climb, pull away or {drop} to drop   Shop {shop}   Car {summon_car}   Costume {next_costume}   Pause {pause}   Camera {camera}"
const DEFEND_HINT := "Move {move}   Jump {jump} (again: flap, hold: glide)   Fire {attack}   Spin {spin}   Roll, pound {roll}   Interact {interact}   Build {build_mode}   Whistle {whistle}   Hall menu {shop}   Costume {next_costume}   Pause {pause}   Camera {camera}"
# Defend Town Hall's warnings (section 9): the edge arrow to the hall while it is hit off screen.
var _arrow: Control
var _arrow_tri: Polygon2D
var _arrow_label: Label
var _arrow_on := false
var _arrow_angle := 0.0
var _arrow_a := 0.0
var _defend_diff := -1 # the menu card's difficulty (0 Cozy, 1 Spooky, 2 Nightmare)
# Defend Town Hall is hidden from release builds until it is finished: no title card and no Ctrl+Alt+D dev menu.
# The editor and debug runs (and the headless tests) still have it. Set this to true to ship the mode.
var DEFEND_ENABLED := OS.is_debug_build()
const DEFEND_ONLY_ACTIONS := ["interact", "build_mode", "kit_prev", "kit_next", "rotate_left", "rotate_right", "whistle"]
# Defend Town Hall's helpers: the roster (set_helpers). (Their role radial is the build loop's, in the world.)
var _roster_panel: PanelContainer
var _roster_list: VBoxContainer
var _roster_on := false
var _role_tex: Array[Texture2D] = []


func _ready() -> void:
	process_mode = Node.PROCESS_MODE_ALWAYS # menus keep working while the night is paused
	_root = Control.new()
	_root.set_anchors_preset(Control.PRESET_FULL_RECT)
	_root.mouse_filter = Control.MOUSE_FILTER_IGNORE
	add_child(_root)
	var theme := Theme.new()
	var body := _font(BODY_PATH, 700)
	if body:
		theme.default_font = body
	_root.theme = theme

	_hurt = ColorRect.new()
	_hurt.color = Color(1.0, 0.25, 0.3, 0.0)
	_hurt.set_anchors_preset(Control.PRESET_FULL_RECT)
	_hurt.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_root.add_child(_hurt)

	# Candy carried (top left).
	_candy_panel = _pill(ORANGE)
	_candy_panel.position = Vector2(28, 22)
	var row := HBoxContainer.new()
	row.add_theme_constant_override("separation", 14)
	_candy_panel.add_child(row)
	row.add_child(_icon(_candy_image()))
	var ccol := VBoxContainer.new()
	ccol.add_theme_constant_override("separation", 0)
	row.add_child(ccol)
	_candy = _display_label(32, CREAM)
	_candy.text = "0"
	ccol.add_child(_candy)
	_shop_hint = _label(15, Color(1.0, 0.8, 0.55, 0.85))
	_prompt(_shop_hint, func() -> String: return Settings.prompts("Hall menu: {shop}" if _defend_on else "Shop: {shop}"))
	ccol.add_child(_shop_hint)
	# Combo meter: candy collected in quick succession (x13), beside the counter.
	_combo = _display_label(40, Color(1.0, 0.86, 0.35))
	_combo.add_theme_constant_override("outline_size", 10)
	_combo.add_theme_color_override("font_outline_color", Color(0.35, 0.12, 0.05))
	_combo.modulate.a = 0.0
	row.add_child(_combo)

	# Area status (top right).
	_area_panel = _pill(TEAL)
	_area_panel.anchor_left = 1.0
	_area_panel.anchor_right = 1.0
	_area_panel.offset_left = -380
	_area_panel.offset_right = -28
	_area_panel.offset_top = 22
	_area_panel.grow_horizontal = Control.GROW_DIRECTION_BEGIN
	var col := VBoxContainer.new()
	col.add_theme_constant_override("separation", 2)
	_area_panel.add_child(col)
	var arow := HBoxContainer.new()
	arow.add_theme_constant_override("separation", 10)
	col.add_child(arow)
	arow.add_child(_icon(_moon_image(), 34))
	_area_name = _display_label(26, Color(0.86, 0.95, 1.0))
	arow.add_child(_area_name)
	_area_line = _label(19, Color(1.0, 0.75, 0.6))
	col.add_child(_area_line)
	_area_houses = _label(19, Color(0.9, 0.85, 1.0))
	col.add_child(_area_houses)
	_area_candy = _label(16, Color(0.9, 0.85, 1.0, 0.8))
	col.add_child(_area_candy)
	_build_defend_panel()
	_build_roster()

	# Callout (milestones) and the area banner.
	_callout = _display_label(64, Color(1, 1, 1))
	_root.add_child(_callout)
	_callout.anchor_left = 0.0
	_callout.anchor_right = 1.0
	_callout.offset_top = 215
	_callout.offset_bottom = 305
	_callout.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	_callout.add_theme_constant_override("outline_size", 14)
	_callout.modulate.a = 0.0
	_banner = _display_label(52, CREAM)
	_banner.add_theme_constant_override("outline_size", 12)
	_root.add_child(_banner)
	_banner.anchor_left = 0.0
	_banner.anchor_right = 1.0
	_banner.offset_top = 96
	_banner.offset_bottom = 160
	_banner.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	_banner.modulate.a = 0.0
	_banner_sub = _label(24, Color(1.0, 0.8, 0.6))
	_root.add_child(_banner_sub)
	_banner_sub.anchor_left = 0.0
	_banner_sub.anchor_right = 1.0
	_banner_sub.offset_top = 160
	_banner_sub.offset_bottom = 196
	_banner_sub.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	_banner_sub.modulate.a = 0.0

	# Toast (bottom centre).
	_toast_panel = _pill(ORANGE)
	_toast_panel.anchor_left = 0.5
	_toast_panel.anchor_right = 0.5
	_toast_panel.anchor_top = 1.0
	_toast_panel.anchor_bottom = 1.0
	_toast_panel.offset_top = -180
	_toast_panel.offset_bottom = -120
	_toast_panel.grow_horizontal = Control.GROW_DIRECTION_BOTH
	_toast = _label(26, CREAM)
	_toast.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	_toast_panel.add_child(_toast)
	_toast_panel.modulate.a = 0.0

	_hint = _label(18, Color(0.85, 0.88, 1.0, 0.9))
	_root.add_child(_hint)
	_hint.anchor_left = 0.0
	_hint.anchor_right = 1.0
	_hint.anchor_top = 1.0
	_hint.anchor_bottom = 1.0
	_hint.offset_top = -64
	_hint.offset_bottom = -24
	_hint.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	_prompt(_hint, func() -> String: return Settings.prompts(DEFEND_HINT if _defend_on else MAIN_HINT))
	_build_arrow()

	_debug = _label(16, Color(0.8, 1.0, 0.8))
	_root.add_child(_debug)
	_debug.position = Vector2(30, 110)
	_debug.visible = false

	_fade = ColorRect.new()
	_fade.color = Color(0.02, 0.02, 0.08, 0.0)
	_fade.set_anchors_preset(Control.PRESET_FULL_RECT)
	_fade.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_root.add_child(_fade)

	# Prompts follow the controller used last (and the Options menu's bindings).
	Settings.input_method_changed.connect(_refresh_prompts)
	Settings.changed.connect(func(section: String, key: String):
		if section == "gameplay" and (key == "hint" or key == "") and _candy_panel.visible:
			_hint.visible = bool(Settings.get_value("gameplay", "hint")))


## Sets a label's (or button's) text from a template with {action} prompts, and keeps it current.
## The source is a template string, or a Callable that returns the text.
func _prompt(node: Control, source: Variant) -> void:
	node.set("text", _prompt_text(source))
	if _prompt_nodes.size() > 160: # drop the closed menus' labels
		_prompt_nodes = _prompt_nodes.filter(func(e: Array) -> bool: return is_instance_valid(e[0]) and not (e[0] as Node).is_queued_for_deletion())
	_prompt_nodes.append([node, source])


func _prompt_text(source: Variant) -> String:
	return str(source.call()) if source is Callable else Settings.prompts(str(source))


func _refresh_prompts() -> void:
	var keep := []
	for entry in _prompt_nodes:
		if is_instance_valid(entry[0]):
			entry[0].set("text", _prompt_text(entry[1]))
			keep.append(entry)
	_prompt_nodes = keep
	if _toast_template != "":
		_toast.text = Settings.prompts(_toast_template)
	if _menu_kind == "options" and _menu:
		_refresh_option_rows()
	elif _menu == null:
		if _candy_panel.visible and bool(Settings.get_value("gameplay", "hint")):
			_hint_t = maxf(_hint_t, 5.0) # show the line again in the new buttons
			_hint.modulate.a = 1.0


func _pill(border: Color, radius := 22) -> PanelContainer:
	var p := PanelContainer.new()
	p.add_theme_stylebox_override("panel", _box(border, radius))
	p.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_root.add_child(p)
	return p


func _box(border: Color, radius := 22, bg := NAVY) -> StyleBoxFlat:
	var sb := StyleBoxFlat.new()
	sb.bg_color = bg
	sb.set_corner_radius_all(radius)
	sb.border_color = border
	sb.set_border_width_all(3)
	sb.content_margin_left = 20
	sb.content_margin_right = 20
	sb.content_margin_top = 10
	sb.content_margin_bottom = 10
	sb.shadow_color = Color(0, 0, 0, 0.3)
	sb.shadow_size = 6
	return sb


func _label(size: int, color: Color) -> Label:
	var l := Label.new()
	l.add_theme_font_size_override("font_size", size)
	l.add_theme_color_override("font_color", color)
	l.add_theme_color_override("font_outline_color", Color(0.05, 0.04, 0.12, 0.9))
	l.add_theme_constant_override("outline_size", 6)
	l.mouse_filter = Control.MOUSE_FILTER_IGNORE
	return l


func _icon(img: Image, size := 44) -> TextureRect:
	var t := TextureRect.new()
	t.texture = ImageTexture.create_from_image(img)
	t.custom_minimum_size = Vector2(size, size)
	t.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
	t.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_CENTERED
	return t


func _candy_image() -> Image:
	# A wrapped candy: round body with stripes and two twisted ends.
	var s := 64
	var img := Image.create(s, s, false, Image.FORMAT_RGBA8)
	for y in s:
		for x in s:
			var p := Vector2(x, y) - Vector2(s, s) * 0.5
			var c := Color(0, 0, 0, 0)
			var body := p.length() / 15.0
			var wing := (absf(p.x) - 17.0) / 12.0
			if wing > 0.0 and wing < 1.0 and absf(p.y) < 4.0 + wing * 11.0:
				c = Color(1.0, 0.55, 0.75)
			if body < 1.0:
				var stripe := int((p.x + p.y + 64.0) / 7.0) % 2 == 0
				c = Color(1.0, 0.45, 0.68) if stripe else Color(1.0, 0.95, 0.92)
				c = c.lightened(0.25 * (1.0 - body)) if p.y < 0 else c
			elif body < 1.18 and c.a == 0.0:
				c = Color(0.4, 0.1, 0.25)
			img.set_pixel(x, y, c)
	return img


func _moon_image() -> Image:
	var s := 64
	var img := Image.create(s, s, false, Image.FORMAT_RGBA8)
	for y in s:
		for x in s:
			var p := Vector2(x, y) - Vector2(s, s) * 0.5
			var d := p.length() / 24.0
			var c := Color(0, 0, 0, 0)
			if d < 1.0:
				c = Color(1.0, 0.95, 0.78)
				if (p - Vector2(-7, -6)).length() < 6.0 or (p - Vector2(8, 5)).length() < 4.0:
					c = Color(0.9, 0.83, 0.65)
			elif d < 1.35:
				c = Color(0.8, 0.82, 1.0, (1.35 - d) / 0.35 * 0.5)
			img.set_pixel(x, y, c)
	return img


# ---------------------------------------------------------------- game -> HUD
func world_started(seed: int) -> void:
	_seed = seed
	if _defend_on:
		# (a new night: Defend Town Hall sends set_defend again if it is still the mode)
		_defend_on = false
		_defend_panel.visible = false
		_area_panel.visible = _candy_panel.visible
		_defend_hp = -1.0
		if _boss_panel:
			_boss_panel.visible = false
			_boss_hp = -1.0
		_arrow_on = false
		_refresh_mode_prompts()
	if _roster_on:
		_roster_on = false
		_roster_panel.visible = false
	_last_value = 0
	_hint_t = 10.0
	_hint.modulate.a = 1.0
	_close_menu(false)
	_debug.text = "world seed %d" % seed
	# Review aid: --options-tab=N opens that Options tab (with --capture= for a screenshot).
	for a: String in OS.get_cmdline_user_args():
		if a.begins_with("--options-tab="):
			_options_tab = clampi(a.substr(14).to_int(), 0, OPTION_TABS.size() - 1)
			_options_from = "pause"
			_build_options.call_deferred()


func set_candy(value: int) -> void:
	_candy.text = "%d" % value
	if value > _last_value and _candy_panel:
		# Punch the counter so every pickup registers.
		_candy_panel.pivot_offset = _candy_panel.size * 0.5
		var tw := create_tween()
		tw.tween_property(_candy_panel, "scale", Vector2(1.12, 1.12), 0.06)
		tw.tween_property(_candy_panel, "scale", Vector2.ONE, 0.18).set_trans(Tween.TRANS_BACK).set_ease(Tween.EASE_OUT)
	_last_value = value


func set_combo(n: int) -> void:
	if n < 2:
		if _combo_n >= 2:
			var fade := create_tween()
			fade.tween_property(_combo, "modulate:a", 0.0, 0.35)
		_combo_n = n
		return
	_combo_n = n
	_combo.text = "x%d" % n
	_combo.modulate.a = 1.0
	_combo.pivot_offset = _combo.size * 0.5
	var tw := create_tween()
	tw.tween_property(_combo, "scale", Vector2(1.3, 1.3), 0.05)
	tw.tween_property(_combo, "scale", Vector2.ONE, 0.2).set_trans(Tween.TRANS_BACK).set_ease(Tween.EASE_OUT)


func set_area(d: Dictionary) -> void:
	_area_name.text = d.get("name", "")
	if not d.get("settlement", false):
		_area_line.text = "Open country"
		_area_line.add_theme_color_override("font_color", Color(0.75, 0.85, 1.0))
		_area_houses.text = ""
		_area_candy.text = ""
		return
	# The goals: monster nests and thorn nests (left / all), houses trick-or-treated and houses cleared
	# (trick-or-treated and all of its candy found; done / all). All four done: all clear.
	var total: int = int(d.get("houses_total", 0))
	var rung: int = int(d.get("houses", 0))
	var cleared: int = int(d.get("cleared", 0))
	var places := "Shops" if d.get("town", false) else "Houses"
	if d.get("complete", false):
		_area_line.text = "All clear!"
		_area_line.add_theme_color_override("font_color", TEAL)
	elif d.get("peaceful", false):
		if rung < total:
			_area_line.text = "%d doorbells left to ring" % (total - rung)
		else:
			_area_line.text = "%d %s left to clear" % [total - cleared, places.to_lower()]
		_area_line.add_theme_color_override("font_color", ORANGE)
	elif d.get("freed", false):
		_area_line.text = "Freed!  The travel gate is awake."
		_area_line.add_theme_color_override("font_color", TEAL)
	else:
		_area_line.text = "Monster nests %d/%d   Thorn nests %d/%d" % [d.get("nests_left", 0), d.get("nests", 0), d.get("hearts_left", 0), d.get("hearts", 0)]
		_area_line.add_theme_color_override("font_color", Color(1.0, 0.72, 0.55))
	_area_houses.text = "%s trick-or-treated %d/%d   Cleared %d/%d" % [places, rung, total, cleared, total]
	_area_candy.text = "Candy %d/%d" % [d.get("candy", 0), d.get("candy_total", 0)]


# ---------------------------------------------------------------- Defend Town Hall
func _build_defend_panel() -> void:
	_defend_panel = _pill(DEFEND_GOLD)
	_defend_panel.anchor_left = 1.0
	_defend_panel.anchor_right = 1.0
	_defend_panel.offset_left = -400
	_defend_panel.offset_right = -28
	_defend_panel.offset_top = 22
	_defend_panel.grow_horizontal = Control.GROW_DIRECTION_BEGIN
	_defend_panel.visible = false
	var col := VBoxContainer.new()
	col.add_theme_constant_override("separation", 4)
	_defend_panel.add_child(col)
	var head := HBoxContainer.new()
	head.add_theme_constant_override("separation", 10)
	col.add_child(head)
	head.add_child(_icon(_hall_image(), 34))
	_defend_wave = _display_label(26, Color(1.0, 0.9, 0.65))
	head.add_child(_defend_wave)
	var spacer := Control.new()
	spacer.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	head.add_child(spacer)
	_defend_left = _label(19, Color(1.0, 0.75, 0.6))
	head.add_child(_defend_left)
	# The hall's bar: a rounded dark track with the fill inside it.
	_defend_bar = PanelContainer.new()
	var track := StyleBoxFlat.new()
	track.bg_color = Color(0.03, 0.03, 0.1, 0.85)
	track.set_corner_radius_all(9)
	track.border_color = Color(DEFEND_GOLD, 0.6)
	track.set_border_width_all(2)
	_defend_bar.add_theme_stylebox_override("panel", track)
	_defend_bar.custom_minimum_size = Vector2(340, 22)
	_defend_bar.mouse_filter = Control.MOUSE_FILTER_IGNORE
	col.add_child(_defend_bar)
	var inner := Control.new()
	inner.mouse_filter = Control.MOUSE_FILTER_IGNORE
	inner.clip_contents = true
	_defend_bar.add_child(inner)
	_defend_fill = ColorRect.new()
	_defend_fill.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_defend_fill.anchor_bottom = 1.0
	_defend_fill.offset_left = 3
	_defend_fill.offset_top = 3
	_defend_fill.offset_bottom = -3
	inner.add_child(_defend_fill)
	_defend_hall = _label(18, Color(0.95, 0.92, 1.0))
	col.add_child(_defend_hall)
	_defend_line = _label(17, Color(1.0, 0.85, 0.55))
	_defend_line.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_defend_line.custom_minimum_size = Vector2(340, 0)
	col.add_child(_defend_line)
	_defend_kit = _label(17, TEAL)
	_defend_kit.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_defend_kit.custom_minimum_size = Vector2(340, 0)
	_defend_kit.visible = false
	col.add_child(_defend_kit)


## Defend Town Hall's HUD (the game sends it a few times a second): {wave, phase (setup / wave / clear / lost),
## timer, waiting (wave 1: the flag starts it), bonus (start-now candy), hall, hall_max, hit, left}.
func set_defend(d: Dictionary) -> void:
	if not _defend_on:
		_defend_on = true
		_area_panel.visible = false
		_defend_panel.visible = _candy_panel.visible
		_refresh_mode_prompts() # (the controls line: Interact, Build, Whistle, Hall menu)
	var phase := str(d.get("phase", "setup"))
	var wave := int(d.get("wave", 1))
	if bool(d.get("endless", false)):
		_defend_wave.text = "Wave %d (Endless)" % wave
	else:
		_defend_wave.text = "Wave %d of %d" % [wave, int(d.get("night_waves", 15))]
	match phase:
		"setup":
			# (how many are coming: the next wave's plan)
			_defend_left.text = "Monsters left: %d" % int(d.get("left", 0)) if int(d.get("left", 0)) > 0 else "Setup"
		"wave":
			_defend_left.text = "Monsters left: %d" % int(d.get("left", 0))
		"clear":
			_defend_left.text = "Cleared!"
		"won":
			_defend_left.text = "Sunrise!"
		_:
			_defend_left.text = "The hall fell"
	# Section 9: the edge arrow while the hall is hit off screen (placed every frame in _process).
	_arrow_on = bool(d.get("arrow", false)) and phase != "lost"
	_arrow_angle = float(d.get("arrow_angle", 0.0))
	var hp := float(d.get("hall", 0.0))
	var mx := maxf(1.0, float(d.get("hall_max", 300.0)))
	var f := clampf(hp / mx, 0.0, 1.0)
	_defend_fill.anchor_right = f # (inside the track's inset: offsets 3 px each side)
	_defend_fill.offset_right = -3.0 if f > 0.02 else 0.0
	# Section 9: teal while healthy, orange below half, red and pulsing below a quarter; a hit flashes it.
	var c := Color(0.45, 1.0, 0.7)
	if f < 0.25:
		c = Color(1.0, 0.32, 0.3).lerp(Color(1.0, 0.6, 0.55), 0.5 + 0.5 * sin(Time.get_ticks_msec() * 0.009))
	elif f < 0.5:
		c = ORANGE
	if bool(d.get("hit", false)):
		c = c.lerp(Color(1, 1, 1), 0.55)
	if bool(d.get("first", false)) and int(Time.get_ticks_msec() / 130) % 2 == 0:
		c = c.lerp(Color(1.0, 0.95, 0.8), 0.8) # the first hit of a wave: the bar flashes
	_defend_fill.color = c
	if _defend_hp >= 0.0 and hp < _defend_hp and bool(d.get("near", true)):
		# A small shake of the bar as the hall is hit (the kid within 25 m of it).
		_defend_bar.position.x = 3.0 if int(Time.get_ticks_msec() / 40) % 2 == 0 else -3.0
		create_tween().tween_property(_defend_bar, "position:x", 0.0, 0.12)
	_defend_hp = hp
	_defend_hall.text = "Town Hall  %d / %d" % [int(ceil(hp)), int(mx)]
	var line := ""
	if phase == "setup":
		if bool(d.get("waiting", false)):
			line = "Press {interact} at the flag to start the first wave."
		else:
			var t := maxi(0, int(ceil(float(d.get("timer", 0.0)))))
			line = "Setup %d:%02d   {interact} at the flag: start now (+%d)" % [t / 60, t % 60, int(d.get("bonus", 0))]
	# Phase 3: build mode's controls, and the kit (the item in hand in brackets).
	_defend_build = bool(d.get("build", false))
	if _defend_build:
		line = "{kit_prev} {kit_next} item   {rotate_left} {rotate_right} turn   {kb:mouse|pad:right stick} distance   {interact} place   {roll} done"
	elif bool(d.get("manning", false)):
		line = "Mouse / {move} aim   {attack} fire   {jump} off"
	var kit: Array = d.get("kit", [])
	var parts := PackedStringArray()
	for i in kit.size():
		parts.append(("[%s]" if i == int(d.get("kit_sel", 0)) and _defend_build else "%s") % str(kit[i]))
	var kit_line := "Kit %d/%d: %s" % [kit.size(), int(d.get("kit_cap", 3)), "  ".join(parts)] if not kit.is_empty() else ""
	if not kit.is_empty() and not _defend_build and phase != "lost":
		kit_line += "   ({build_mode} to build)"
	_defend_kit.text = Settings.prompts(kit_line)
	_defend_kit.visible = kit_line != ""
	# (set straight from the template every update: it follows the controller in use within a tenth of a second)
	_defend_template = line
	_defend_line.text = Settings.prompts(line)
	_defend_line.visible = line != ""
	_defend_extra(d)
	_defend_bell(d)


# ---- Defend Town Hall phase 5: the "Next:" line in the panel and the boss's wide bar across the top.
var _defend_next: Label
var _boss_panel: PanelContainer
var _boss_name: Label
var _boss_fill: ColorRect
var _boss_trail: ColorRect
var _boss_hp := -1.0
var _boss_trail_f := 1.0


func _build_defend_extra() -> void:
	_defend_next = _label(17, Color(0.95, 0.8, 1.0))
	_defend_next.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_defend_next.custom_minimum_size = Vector2(340, 0)
	_defend_next.visible = false
	_defend_line.get_parent().add_child(_defend_next)
	# The boss bar: a wide plum pill at the top centre, the name above a long segmented track.
	_boss_panel = _pill(Color(0.86, 0.38, 1.0))
	_boss_panel.anchor_left = 0.5
	_boss_panel.anchor_right = 0.5
	_boss_panel.offset_left = -330
	_boss_panel.offset_right = 330
	_boss_panel.offset_top = 22
	_boss_panel.grow_horizontal = Control.GROW_DIRECTION_BOTH
	_boss_panel.visible = false
	_boss_panel.mouse_filter = Control.MOUSE_FILTER_IGNORE # (_pill already put it under the HUD's root)
	var col := VBoxContainer.new()
	col.add_theme_constant_override("separation", 4)
	_boss_panel.add_child(col)
	_boss_name = _display_label(24, Color(0.97, 0.85, 1.0))
	_boss_name.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	col.add_child(_boss_name)
	var bar := PanelContainer.new()
	var track := StyleBoxFlat.new()
	track.bg_color = Color(0.05, 0.02, 0.1, 0.9)
	track.set_corner_radius_all(10)
	track.border_color = Color(0.86, 0.38, 1.0, 0.7)
	track.set_border_width_all(2)
	bar.add_theme_stylebox_override("panel", track)
	bar.custom_minimum_size = Vector2(620, 24)
	bar.mouse_filter = Control.MOUSE_FILTER_IGNORE
	col.add_child(bar)
	var inner := Control.new()
	inner.mouse_filter = Control.MOUSE_FILTER_IGNORE
	inner.clip_contents = true
	bar.add_child(inner)
	_boss_trail = ColorRect.new()
	_boss_trail.color = Color(1.0, 0.9, 0.75)
	_boss_trail.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_boss_trail.anchor_bottom = 1.0
	_boss_trail.offset_left = 3
	_boss_trail.offset_top = 3
	_boss_trail.offset_bottom = -3
	inner.add_child(_boss_trail)
	_boss_fill = ColorRect.new()
	_boss_fill.color = Color(0.86, 0.38, 1.0)
	_boss_fill.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_boss_fill.anchor_bottom = 1.0
	_boss_fill.offset_left = 3
	_boss_fill.offset_top = 3
	_boss_fill.offset_bottom = -3
	inner.add_child(_boss_fill)
	# Notches every tenth, so the long bar reads in chunks.
	for i in range(1, 10):
		var notch := ColorRect.new()
		notch.color = Color(0.05, 0.02, 0.1, 0.55)
		notch.mouse_filter = Control.MOUSE_FILTER_IGNORE
		notch.anchor_left = i / 10.0
		notch.anchor_right = i / 10.0
		notch.anchor_bottom = 1.0
		notch.offset_right = 2
		inner.add_child(notch)


## From set_defend: {next: "Next: ..." during setup} and {boss: {name, hp, max}} while a boss is out.
func _defend_extra(d: Dictionary) -> void:
	if _defend_next == null:
		_build_defend_extra()
	var nxt := str(d.get("next", ""))
	_defend_next.text = nxt
	_defend_next.visible = nxt != ""
	var b: Dictionary = d.get("boss", {})
	if b.is_empty():
		_boss_panel.visible = false
		_boss_hp = -1.0
		return
	_boss_panel.visible = _candy_panel.visible
	_boss_name.text = str(b.get("name", "Boss"))
	var hp := float(b.get("hp", 0.0))
	var f := clampf(hp / maxf(1.0, float(b.get("max", 1.0))), 0.0, 1.0)
	_boss_fill.anchor_right = f
	_boss_fill.offset_right = -3.0 if f > 0.01 else 0.0
	if _boss_hp < 0.0 or f > _boss_trail_f:
		_boss_trail_f = f
	elif f < _boss_trail_f:
		# The pale chunk just lost drains after the fill (a tween per update would stack: ease it here).
		_boss_trail_f = maxf(f, _boss_trail_f - 0.02)
	_boss_trail.anchor_right = _boss_trail_f
	_boss_trail.offset_right = -3.0 if _boss_trail_f > 0.01 else 0.0
	_boss_fill.color = Color(0.86, 0.38, 1.0).lerp(Color(1, 1, 1), 0.5) if _boss_hp >= 0.0 and hp < _boss_hp else Color(0.86, 0.38, 1.0)
	_boss_hp = hp


## The controls line and the shop hint follow the mode (Defend Town Hall: Interact, Build, Whistle, Hall menu).
func _refresh_mode_prompts() -> void:
	if _hint:
		_hint.text = Settings.prompts(DEFEND_HINT if _defend_on else MAIN_HINT)
	if _shop_hint:
		_shop_hint.text = Settings.prompts("Hall menu: {shop}" if _defend_on else "Shop: {shop}")


# ---- Defend Town Hall phase 6: the edge arrow, the results screen, the menu card's night setup.
func _build_arrow() -> void:
	_arrow = Control.new()
	_arrow.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_root.add_child(_arrow)
	var shape := PackedVector2Array([Vector2(36, 0), Vector2(-14, -24), Vector2(-3, 0), Vector2(-14, 24)])
	var ink := Polygon2D.new()
	var big := PackedVector2Array()
	for p in shape:
		big.append(p * 1.25 + Vector2(-2, 0))
	ink.polygon = big
	ink.color = Color(0.12, 0.04, 0.16, 0.9)
	_arrow_tri = Polygon2D.new()
	_arrow_tri.polygon = shape
	_arrow_tri.color = Color(1.0, 0.42, 0.34)
	var holder := Node2D.new()
	holder.name = "Point"
	holder.add_child(ink)
	holder.add_child(_arrow_tri)
	_arrow.add_child(holder)
	_arrow_label = _display_label(22, Color(1.0, 0.9, 0.75))
	_arrow_label.text = "Town Hall!"
	_arrow.add_child(_arrow_label)
	_arrow.modulate.a = 0.0


## Places the edge arrow on the screen's edge toward the hall (from set_defend's angle), pulsing.
func _update_arrow(delta: float) -> void:
	if _arrow == null:
		return
	var want := 1.0 if _arrow_on and _defend_on and _candy_panel.visible and _menu == null else 0.0
	_arrow_a = move_toward(_arrow_a, want, delta * 5.0)
	_arrow.modulate.a = _arrow_a
	_arrow.visible = _arrow_a > 0.01
	if not _arrow.visible:
		return
	var vs := get_viewport().get_visible_rect().size
	var c := vs * 0.5
	var dir := Vector2.from_angle(_arrow_angle)
	var half := c - Vector2(80, 80)
	var tx := absf(half.x / dir.x) if absf(dir.x) > 0.0001 else 1e9
	var ty := absf(half.y / dir.y) if absf(dir.y) > 0.0001 else 1e9
	_arrow.position = c + dir * minf(tx, ty)
	var point: Node2D = _arrow.get_node("Point")
	point.rotation = _arrow_angle
	var pulse := 1.0 + 0.14 * sin(Time.get_ticks_msec() * 0.012)
	point.scale = Vector2(pulse, pulse)
	_arrow_label.position = -dir * 62.0 - _arrow_label.size * 0.5


## A star for the results (filled gold, or an empty plum one), outlined like the other HUD icons.
func _star_image(filled: bool) -> Image:
	var s := 64
	var img := Image.create(s, s, false, Image.FORMAT_RGBA8)
	var inner := PackedVector2Array()
	var outer := PackedVector2Array()
	for i in 10:
		var a := -PI * 0.5 + float(i) * PI / 5.0
		var r := 27.0 if i % 2 == 0 else 11.5
		inner.append(Vector2(32, 34) + Vector2(cos(a), sin(a)) * r)
		outer.append(Vector2(32, 34) + Vector2(cos(a), sin(a)) * (r + 3.5))
	for y in s:
		for x in s:
			var p := Vector2(x + 0.5, y + 0.5)
			if Geometry2D.is_point_in_polygon(p, inner):
				var c := Color(1.0, 0.8, 0.28) if filled else Color(0.24, 0.2, 0.4)
				if p.y < 30.0:
					c = c.lightened(0.3 if filled else 0.12) # (the painterly sheen on the upper half)
				img.set_pixel(x, y, c)
			elif Geometry2D.is_point_in_polygon(p, outer):
				img.set_pixel(x, y, Color(0.18, 0.07, 0.2) if filled else Color(0.55, 0.5, 0.75, 0.8))
	return img


## The night's results (FestivalGame.defend_show_results): the title, the stars, the numbers and the choices. It
## fades up over the world (the monsters' party, or the sunrise) and only a choice closes it.
func show_defend_results(d: Dictionary) -> void:
	var won := bool(d.get("won", false))
	var accent := DEFEND_GOLD if won else Color(1.0, 0.58, 0.52)
	var list := _open_menu(str(d.get("title", "")), str(d.get("sub", "")), accent)
	_menu_kind = "results"
	_menu.offset_left = -450
	_menu.offset_right = 450
	var title: Label = list.get_child(0)
	title.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	title.custom_minimum_size = Vector2(820, 0)
	var stars := int(d.get("stars", 0))
	var row := HBoxContainer.new()
	row.alignment = BoxContainer.ALIGNMENT_CENTER
	row.add_theme_constant_override("separation", 18)
	list.add_child(row)
	for i in 3:
		var st := _icon(_star_image(i < stars), 72)
		st.pivot_offset = Vector2(36, 36)
		st.scale = Vector2.ZERO
		row.add_child(st)
		var tw := st.create_tween()
		tw.tween_interval(0.9 + 0.25 * i)
		tw.tween_property(st, "scale", Vector2.ONE, 0.35).set_trans(Tween.TRANS_BACK).set_ease(Tween.EASE_OUT)
	if bool(d.get("retried", false)):
		var note := _label(17, Color(0.9, 0.85, 1.0, 0.85))
		note.text = "A wave was tried again tonight: two stars at most."
		note.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
		list.add_child(note)
	var grid := GridContainer.new()
	grid.columns = 2
	grid.add_theme_constant_override("h_separation", 40)
	grid.add_theme_constant_override("v_separation", 4)
	grid.size_flags_horizontal = Control.SIZE_SHRINK_CENTER
	list.add_child(grid)
	var rows := [
		["Waves cleared", "%d" % int(d.get("waves", 0))],
		["Town Hall", "%d / %d" % [int(d.get("hall", 0)), int(d.get("hall_max", 300))]],
		["Candy banked", "%d" % int(d.get("candy", 0))],
		["Monsters popped", "%d" % int(d.get("popped", 0))],
		["Difficulty", "%s   (best: wave %d)" % [str(d.get("difficulty", "Spooky")), int(d.get("best", 0))]],
	]
	for r in rows:
		var k := _label(22, Color(0.85, 0.82, 1.0))
		k.text = r[0]
		grid.add_child(k)
		var v := _display_label(26, CREAM)
		v.text = r[1]
		grid.add_child(v)
	var gap := Control.new()
	gap.custom_minimum_size = Vector2(0, 8)
	list.add_child(gap)
	var first: Button = null
	for o in d.get("options", []):
		var id := str(o[0])
		var b := _menu_button()
		b.text = str(o[1])
		b.alignment = HORIZONTAL_ALIGNMENT_CENTER
		b.custom_minimum_size = Vector2(380, 0)
		b.size_flags_horizontal = Control.SIZE_SHRINK_CENTER
		b.mouse_entered.connect(b.grab_focus)
		b.pressed.connect(func():
			_close_menu(false)
			_menu_kind = ""
			defend_choice.emit(id))
		list.add_child(b)
		if first == null:
			first = b
	if first:
		first.grab_focus()
	_menu_opened_frame = Engine.get_process_frames()
	# The screen fades to the results (section 9): the world dims, then the panel comes up.
	_menu_dim.color.a = 0.0
	create_tween().tween_property(_menu_dim, "color:a", 0.5 if won else 0.72, 1.2)
	_menu.modulate.a = 0.0
	create_tween().tween_property(_menu, "modulate:a", 1.0, 0.8).set_delay(0.35)


## The game's summary for the Defend card: {won, waves_total, difficulty, names, best[], stars[], save {wave, ...}}.
func _defend_info() -> Dictionary:
	var g := get_tree().current_scene
	return g.defend_menu_info() if g and g.has_method("defend_menu_info") else {}


## The Defend card's night setup: Continue (a saved night), the difficulty, a new night or Endless (after a win).
func _defend_menu() -> void:
	var info := _defend_info()
	var won := bool(info.get("won", false))
	var names: Array = info.get("names", ["Cozy", "Spooky", "Nightmare"])
	var best: Array = info.get("best", [0, 0, 0])
	var stars: Array = info.get("stars", [0, 0, 0])
	if _defend_diff < 0:
		_defend_diff = int(info.get("difficulty", 1))
	if _defend_diff == 2 and not won:
		_defend_diff = 1
	var list := _open_menu("Defend Town Hall", "Monsters are marching on the Town Hall. Hold it through the night!", DEFEND_GOLD)
	_menu_kind = "sub"
	_menu_back = func():
		_menu_back = Callable()
		show_main_menu("defend")
	_menu.offset_left = -440
	_menu.offset_right = 440
	var focus: Button = null
	var save: Dictionary = info.get("save", {})
	if not save.is_empty():
		var c := _menu_button()
		var sd := int(save.get("difficulty", 1))
		c.text = "Continue: wave %d  (%s%s)" % [int(save.get("wave", 1)), str(names[clampi(sd, 0, 2)]), ", Endless" if bool(save.get("endless", false)) else ""]
		c.alignment = HORIZONTAL_ALIGNMENT_CENTER
		c.custom_minimum_size = Vector2(460, 0)
		c.size_flags_horizontal = Control.SIZE_SHRINK_CENTER
		c.mouse_entered.connect(c.grab_focus)
		c.pressed.connect(func(): _defend_go("continue"))
		list.add_child(c)
		focus = c
	var head := _display_label(26, DEFEND_GOLD)
	head.text = "Difficulty"
	head.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	list.add_child(head)
	var row := HBoxContainer.new()
	row.alignment = BoxContainer.ALIGNMENT_CENTER
	row.add_theme_constant_override("separation", 14)
	list.add_child(row)
	var desc := _label(19, Color(0.92, 0.88, 1.0))
	desc.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	desc.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	desc.custom_minimum_size = Vector2(780, 0)
	var picks: Array[Button] = []
	for i in 3:
		var b := _menu_button()
		b.alignment = HORIZONTAL_ALIGNMENT_CENTER
		b.custom_minimum_size = Vector2(250, 0)
		var locked := i == 2 and not won
		b.disabled = locked
		b.focus_mode = Control.FOCUS_NONE if locked else Control.FOCUS_ALL
		b.mouse_entered.connect(_hover_focus.bind(b))
		b.pressed.connect(func():
			_defend_diff = i
			_defend_diff_refresh(picks, names, desc, best, stars, won))
		row.add_child(b)
		picks.append(b)
	list.add_child(desc)
	_defend_diff_refresh(picks, names, desc, best, stars, won)
	var start := _menu_button()
	start.text = "Start a new night"
	start.pressed.connect(func(): _defend_go("new"))
	var endless := _menu_button()
	endless.text = "Endless" if won else "Endless  (win a night first)"
	endless.disabled = not won
	endless.focus_mode = Control.FOCUS_ALL if won else Control.FOCUS_NONE
	endless.pressed.connect(func(): _defend_go("endless"))
	var back := _menu_button()
	back.text = "Back"
	back.pressed.connect(func(): _menu_back.call())
	for b: Button in [start, endless, back]:
		b.alignment = HORIZONTAL_ALIGNMENT_CENTER
		b.custom_minimum_size = Vector2(460, 0)
		b.size_flags_horizontal = Control.SIZE_SHRINK_CENTER
		b.mouse_entered.connect(_hover_focus.bind(b))
		list.add_child(b)
	(focus if focus else start).grab_focus()
	_menu_opened_frame = Engine.get_process_frames()


func _defend_diff_refresh(picks: Array[Button], names: Array, desc: Label, best: Array, stars: Array, won: bool) -> void:
	const BLURB := [
		"The hall is twice as strong and the waves are smaller. A gentle night.",
		"The night as it was meant to be.",
		"Every wave is bigger (x1.3). For heroes who have already won a night.",
	]
	for i in picks.size():
		var b := picks[i]
		var label := str(names[i])
		if i == 2 and not won:
			b.text = "%s  (win a night)" % label
		else:
			b.text = ("> %s <" % label) if i == _defend_diff else label
		var on := i == _defend_diff
		b.add_theme_stylebox_override("normal", _box(DEFEND_GOLD if on else Color(0.4, 0.4, 0.7), 14, Color(0.24, 0.17, 0.3, 0.95) if on else Color(0.12, 0.12, 0.26, 0.95)))
	var d := clampi(_defend_diff, 0, 2)
	var best_line := "Best on %s: wave %d, %d of 3 stars" % [str(names[d]), int(best[d]), int(stars[d])] if int(best[d]) > 0 else "No waves cleared on %s yet." % str(names[d])
	desc.text = "%s\n%s" % [BLURB[d], best_line]


func _hover_focus(b: Button) -> void:
	if not b.disabled:
		b.grab_focus()


func _defend_go(choice: String) -> void:
	_close_menu(false)
	_menu_kind = ""
	_menu_back = Callable()
	_set_play_hud(true)
	Saves.new_game()
	defend_start.emit(choice, clampi(_defend_diff, 0, 2))


# ---- Defend Town Hall phase 6: the Town Hall bell's pip, under the hall's bar (section 9).
var _bell_row: HBoxContainer
var _bell_fill: ColorRect
var _bell_text: Label


func _build_defend_bell() -> void:
	_bell_row = HBoxContainer.new()
	_bell_row.add_theme_constant_override("separation", 8)
	_bell_row.mouse_filter = Control.MOUSE_FILTER_IGNORE
	var col := _defend_hall.get_parent()
	col.add_child(_bell_row)
	col.move_child(_bell_row, _defend_hall.get_index() + 1)
	_bell_row.add_child(_icon(_bell_image(), 26))
	var track := PanelContainer.new()
	var sb := StyleBoxFlat.new()
	sb.bg_color = Color(0.03, 0.03, 0.1, 0.85)
	sb.set_corner_radius_all(6)
	sb.border_color = Color(DEFEND_GOLD, 0.55)
	sb.set_border_width_all(2)
	track.add_theme_stylebox_override("panel", sb)
	track.custom_minimum_size = Vector2(70, 14)
	track.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	track.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_bell_row.add_child(track)
	var inner := Control.new()
	inner.mouse_filter = Control.MOUSE_FILTER_IGNORE
	inner.clip_contents = true
	track.add_child(inner)
	_bell_fill = ColorRect.new()
	_bell_fill.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_bell_fill.anchor_bottom = 1.0
	_bell_fill.offset_left = 2
	_bell_fill.offset_top = 2
	_bell_fill.offset_bottom = -2
	inner.add_child(_bell_fill)
	_bell_text = _label(16, Color(1.0, 0.88, 0.6))
	_bell_row.add_child(_bell_text)


## From set_defend: {bell: -1 not bought, else its charge 0..1; bell_left: seconds to go}.
func _defend_bell(d: Dictionary) -> void:
	var f := float(d.get("bell", -1.0))
	if _bell_row == null:
		if f < 0.0:
			return
		_build_defend_bell()
	_bell_row.visible = f >= 0.0
	if f < 0.0:
		return
	f = clampf(f, 0.0, 1.0)
	_bell_fill.anchor_right = f
	_bell_fill.offset_right = -2.0 if f > 0.03 else 0.0
	if f >= 1.0:
		# Charged: the pip glows and pulses gold.
		var k := 0.5 + 0.5 * sin(Time.get_ticks_msec() * 0.006)
		_bell_fill.color = DEFEND_GOLD.lerp(Color(1.0, 0.97, 0.8), k * 0.6)
		_bell_text.text = Settings.prompts("Bell ready: {interact} at the rope")
		_bell_text.add_theme_color_override("font_color", DEFEND_GOLD.lerp(Color(1, 1, 1), k * 0.35))
	else:
		var s := maxi(0, int(ceil(float(d.get("bell_left", 0.0)))))
		_bell_fill.color = Color(0.62, 0.5, 0.3)
		_bell_text.text = "Bell recharging %d:%02d" % [s / 60, s % 60]
		_bell_text.add_theme_color_override("font_color", Color(0.85, 0.8, 0.7))


## The Town Hall bell: a gilt bell with a dark mouth and its clapper (the HUD's pip).
func _bell_image() -> Image:
	var s := 64
	var img := Image.create(s, s, false, Image.FORMAT_RGBA8)
	var ink := Color(0.25, 0.12, 0.2)
	var shine := Color(1.0, 0.95, 0.75)
	for y in s:
		for x in s:
			var c := Color(0, 0, 0, 0)
			var dx := absf(x + 0.5 - 32.0)
			var fy := float(y) + 0.5
			# The crown (a little loop), the body flaring to the lip, the clapper's ball under it.
			var half := -1.0
			if fy >= 14.0 and fy < 48.0:
				var t := (fy - 14.0) / 34.0
				half = 9.0 + 6.0 * t + 9.0 * pow(t, 4.0)
			elif fy >= 48.0 and fy < 52.0:
				half = 25.0
			var crown := Vector2(x + 0.5 - 32.0, fy - 10.0).length()
			var ball := Vector2(x + 0.5 - 32.0, fy - 56.0).length()
			if half > 0.0 and dx < half + 2.0:
				c = ink
				if dx < half:
					c = DEFEND_GOLD if dx > half * 0.35 or x > 32 else shine
					if fy >= 48.0:
						c = Color(0.95, 0.62, 0.25)
			elif absf(crown - 5.0) < 2.4 and fy < 14.0:
				c = DEFEND_GOLD if absf(crown - 5.0) < 1.2 else ink
			elif ball < 5.0:
				c = ink if ball > 3.4 else Color(0.5, 0.42, 0.5)
			img.set_pixel(x, y, c)
	return img


## The Town Hall: a little columned hall with a pediment and steps (the mode card and the HUD).
func _hall_image() -> Image:
	var s := 64
	var img := Image.create(s, s, false, Image.FORMAT_RGBA8)
	var stone := Color(1.0, 0.93, 0.8)
	var shade := Color(0.82, 0.74, 0.62)
	var roof := DEFEND_GOLD
	var ink := Color(0.25, 0.12, 0.2)
	for y in s:
		for x in s:
			var c := Color(0, 0, 0, 0)
			var dx := absf(x - 31.5)
			if y >= 8 and y < 22 and dx < (y - 8) * 2.1 + 2.0: # the pediment
				c = roof if dx < (y - 8) * 2.1 - 1.0 and y < 20 else ink
			elif y >= 22 and y < 26 and dx < 28: # the entablature
				c = stone if y < 25 else shade
			elif y >= 26 and y < 50 and dx < 25: # the colonnade: five columns, dark between
				var cx := int(x - 7) % 12
				c = (stone if cx < 4 else shade) if cx < 6 else Color(0.16, 0.12, 0.3)
				if dx < 4.5 and y > 34: # the door
					c = Color(0.95, 0.62, 0.28)
			elif y >= 50 and y < 58 and dx < 25 + (y - 50) * 0.6: # the steps
				c = stone if (y - 50) % 3 != 2 else shade
			img.set_pixel(x, y, c)
	return img


# ---------------------------------------------------------------- Defend Town Hall: helpers
## The role icons (as over the helpers' heads): footprints (Follow), a spanner (Crew), a bucket (Collect).
func _role_icon(role: int) -> Texture2D:
	if _role_tex.is_empty():
		for r in 3:
			_role_tex.append(ImageTexture.create_from_image(_role_image(r)))
	return _role_tex[clampi(role, 0, 2)]


func _role_image(role: int) -> Image:
	var s := 64
	var img := Image.create(s, s, false, Image.FORMAT_RGBA8)
	var rims := [TEAL, DEFEND_GOLD, ORANGE]
	var rim: Color = rims[role]
	var navy := Color(0.07, 0.08, 0.2, 0.92)
	var ink := Color(0.25, 0.12, 0.2)
	for y in s:
		for x in s:
			var p := Vector2(x + 0.5, y + 0.5)
			var r := p.distance_to(Vector2(32, 32))
			var c := Color(0, 0, 0, 0)
			if r < 30.5:
				c = rim if r > 27.0 else navy
			var fg := false
			var col := CREAM
			var dark := false
			if role == 0:
				for o: Vector2 in [Vector2(24, 38), Vector2(40, 24)]:
					var q := (p - o).rotated(-0.25)
					var h := (p - (o + Vector2(2.3, 11.5).rotated(0.25))).rotated(-0.25)
					fg = fg or Vector2(q.x / 5.2, q.y / 8.0).length() < 1.0 or Vector2(h.x / 4.0, h.y / 3.6).length() < 1.0
				col = Color(0.75, 1.0, 0.92)
			elif role == 1:
				var a := Vector2(20, 45)
				var b := Vector2(38, 27)
				var head := Vector2(41, 23)
				var ab := b - a
				var t := clampf((p - a).dot(ab) / ab.length_squared(), 0.0, 1.0)
				var jaw := (p - head).rotated(PI * 0.25)
				fg = ((a + ab * t).distance_to(p) < 4.2 or p.distance_to(head) < 9.5) and not (jaw.y < -1.0 and absf(jaw.x) < 3.6)
				dark = p.distance_to(a) < 1.8
				col = Color(1.0, 0.86, 0.5)
			else:
				var t := (p.y - 27.0) / 19.0
				var half := 14.0 - 3.5 * t
				var body := t >= 0.0 and t <= 1.0 and absf(p.x - 32.0) < half
				var handle := absf(p.distance_to(Vector2(32, 28)) - 11.0) < 1.6 and p.y < 27.0
				var lip := body and t < 0.14
				fg = body or handle
				col = CREAM if handle else (Color(1.0, 0.78, 0.45) if lip else Color(1.0, 0.55, 0.18))
				var eye := body and not lip and (p.distance_to(Vector2(27, 34)) < 2.4 or p.distance_to(Vector2(37, 34)) < 2.4)
				var mouth := body and absf(p.y - 40.5 - 0.04 * (p.x - 32.0) * (p.x - 32.0)) < 1.3 and absf(p.x - 32.0) < 6.5
				dark = eye or mouth
			if fg and r < 27.0:
				c = ink if dark else col
			img.set_pixel(x, y, c)
	return img


## The helper roster (section 11), bottom left: each helper's role icon, name and, for a collector, its bucket.
func _build_roster() -> void:
	_roster_panel = _pill(DEFEND_GOLD, 18)
	_roster_panel.anchor_top = 1.0
	_roster_panel.anchor_bottom = 1.0
	_roster_panel.offset_left = 28
	_roster_panel.offset_bottom = -92
	_roster_panel.grow_vertical = Control.GROW_DIRECTION_BEGIN
	_roster_panel.visible = false
	_roster_list = VBoxContainer.new()
	_roster_list.add_theme_constant_override("separation", 2)
	_roster_panel.add_child(_roster_list)


## [{name, role (0 follow, 1 crew, 2 collect), carry, cap, spooked}], sent when it changes.
func set_helpers(list: Array) -> void:
	for c in _roster_list.get_children():
		c.queue_free()
	_roster_on = not list.is_empty()
	_roster_panel.visible = _roster_on and _candy_panel.visible
	var head := _label(15, Color(1.0, 0.85, 0.55, 0.9))
	_prompt(head, "Helpers   Whistle {whistle}")
	_roster_list.add_child(head)
	for h: Dictionary in list:
		var row := HBoxContainer.new()
		row.add_theme_constant_override("separation", 8)
		row.mouse_filter = Control.MOUSE_FILTER_IGNORE
		row.add_child(_icon(_role_icon(int(h.get("role", 0))).get_image(), 30))
		var n := _label(19, CREAM)
		n.text = str(h.get("name", ""))
		row.add_child(n)
		if int(h.get("role", 0)) == 2:
			var c := _label(18, ORANGE if int(h.get("carry", 0)) < int(h.get("cap", 20)) else Color(1.0, 0.6, 0.4))
			c.text = "%d/%d" % [int(h.get("carry", 0)), int(h.get("cap", 20))]
			row.add_child(c)
		if bool(h.get("spooked", false)):
			var sp := _label(18, Color(0.75, 0.9, 1.0))
			sp.text = "spooked!"
			row.add_child(sp)
		_roster_list.add_child(row)


## Defend Town Hall's Helpers tab in the hall menu (open_shop with `helpers`): the six costume kids on a little
## stage, each tile with its state and price. kids: [{id, name, state (hire / full / hired), status, perk, desc,
## enabled}]; info: {hired, room, price, waves, cap}; previews: a model per kid. The Costumes tab (the kid's own
## costumes in this mode) uses the same panel: states wear / worn / unlock / locked (a silhouette), info
## {costumes: true, unlocked, count, waves}.
func _helpers_tab(list: VBoxContainer, kids: Array, info: Dictionary, previews: Array, focus_id: String) -> void:
	var tiles := _build_helpers_panel(list, kids, info, previews)
	var first: Button = null
	var wanted: Button = null
	for b in tiles:
		if str(b.get_meta("id")) == focus_id:
			wanted = b
		if first == null and not b.disabled:
			first = b
	if first == null and not tiles.is_empty():
		first = tiles[0]
	var close := _finish_menu(list, wanted if wanted else first)
	const COLS := 3
	var n := tiles.size()
	for i in n:
		var b := tiles[i]
		if i % COLS > 0:
			b.focus_neighbor_left = b.get_path_to(tiles[i - 1])
		if i % COLS < COLS - 1 and i + 1 < n:
			b.focus_neighbor_right = b.get_path_to(tiles[i + 1])
		if i >= COLS:
			b.focus_neighbor_top = b.get_path_to(tiles[i - COLS])
		b.focus_neighbor_bottom = b.get_path_to(tiles[i + COLS] if i + COLS < n else close)
		b.focus_next = b.get_path_to(tiles[i + 1] if i + 1 < n else close)
		if i > 0:
			b.focus_previous = b.get_path_to(tiles[i - 1])
	if n > 0:
		close.focus_neighbor_top = close.get_path_to(tiles[n - 1])
		close.focus_previous = close.get_path_to(tiles[n - 1])


## Fills `parent` with the Helpers panel (the room line, the stage, the grid of kids) and returns the tiles.
## A tile's press emits helper_pick(id): the game hires an unlocked kid, or unlocks a costume it can.
func _build_helpers_panel(parent: Control, kids: Array, info: Dictionary, previews: Array) -> Array[Button]:
	var line := _label(19, Color(1.0, 0.85, 0.55))
	if bool(info.get("costumes", false)):
		# The Costumes tab (the kid's own costumes in this mode): the same stage and tiles.
		line.text = "Unlocked %d of %d   Waves cleared in total, every night: %d   Switch with {next_costume}" % [
			int(info.get("unlocked", 2)), int(info.get("count", 6)), int(info.get("waves", 0))]
		line.text = Settings.prompts(line.text)
	else:
		line.text = "Hired %d of %d   Next hire %d candy   Carry %d" % [
			int(info.get("hired", 0)), int(info.get("room", 2)), int(info.get("price", 80)), int(info.get("cap", 20))]
	line.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	parent.add_child(line)
	var screen_h := get_viewport().get_visible_rect().size.y
	var pivot := _preview_stage(parent, 2.7, clampf(screen_h * 0.24, 140.0, 250.0))
	var grid := GridContainer.new()
	grid.columns = 3
	grid.add_theme_constant_override("h_separation", 12)
	grid.add_theme_constant_override("v_separation", 12)
	var center := CenterContainer.new()
	center.add_child(grid)
	parent.add_child(center)
	var tiles: Array[Button] = []
	for i in kids.size():
		var k: Dictionary = kids[i]
		var b := _helper_tile(k, Vector2(316, 150)) # (room for the perk line)
		var id := str(k["id"])
		b.set_meta("id", id)
		b.pressed.connect(func(): helper_pick.emit(id))
		grid.add_child(b)
		tiles.append(b)
		var prev: Node3D = previews[i] if i < previews.size() else null
		if prev:
			prev.visible = false
			pivot.add_child(prev)
		b.focus_entered.connect(func():
			for c in pivot.get_children():
				c.visible = c == prev)
	return tiles


func _helper_tile(k: Dictionary, tile_size: Vector2) -> Button:
	var b := _menu_button()
	b.custom_minimum_size = tile_size
	b.disabled = not bool(k.get("enabled", false))
	b.focus_mode = Control.FOCUS_ALL # (locked and unaffordable kids stay browsable: their stage, their hint)
	b.mouse_entered.connect(b.grab_focus)
	var state := str(k.get("state", "locked"))
	var v := VBoxContainer.new()
	v.set_anchors_preset(Control.PRESET_FULL_RECT)
	v.offset_left = 16
	v.offset_right = -16
	v.offset_top = 10
	v.offset_bottom = -8
	v.add_theme_constant_override("separation", 3)
	v.mouse_filter = Control.MOUSE_FILTER_IGNORE
	b.add_child(v)
	# (states: the Helpers tab's hire / full / hired; the Costumes tab's wear / worn / unlock / locked)
	var title := _display_label(24, Color(0.6, 0.58, 0.75) if state == "locked" else (TEAL if state in ["hired", "worn"] else CREAM))
	title.text = str(k.get("name", ""))
	v.add_child(title)
	var colors := {"hire": ORANGE, "wear": ORANGE, "unlock": DEFEND_GOLD, "hired": TEAL, "worn": TEAL, "full": Color(0.7, 0.7, 0.82), "locked": Color(0.7, 0.66, 0.9)}
	var st := _label(20, colors.get(state, CREAM) if not (b.disabled and state in ["hire", "unlock"]) else Color(0.6, 0.6, 0.72))
	st.text = str(k.get("status", ""))
	v.add_child(st)
	# Section 7's costume perk: one line, gold (dimmed with the rest of a locked kid).
	var perk := str(k.get("perk", ""))
	if perk != "":
		var p := _label(15, Color(1.0, 0.84, 0.45) if state != "locked" else Color(0.85, 0.78, 0.6, 0.8))
		p.text = perk
		p.clip_text = true
		p.text_overrun_behavior = TextServer.OVERRUN_TRIM_ELLIPSIS
		p.custom_minimum_size = Vector2(tile_size.x - 32.0, 0)
		v.add_child(p)
	var d := _label(15, Color(0.82, 0.82, 1.0, 0.85))
	d.text = str(k.get("desc", ""))
	d.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	d.custom_minimum_size = Vector2(tile_size.x - 32.0, 0)
	d.max_lines_visible = 2
	v.add_child(d)
	return b


func banner(title: String, sub: String) -> void:
	_banner.text = Settings.prompts(title)
	_banner_sub.text = Settings.prompts(sub)
	var tw := create_tween()
	tw.tween_property(_banner, "modulate:a", 1.0, 0.4)
	tw.parallel().tween_property(_banner_sub, "modulate:a", 1.0 if sub != "" else 0.0, 0.4)
	tw.tween_interval(2.4)
	tw.tween_property(_banner, "modulate:a", 0.0, 0.8)
	tw.parallel().tween_property(_banner_sub, "modulate:a", 0.0, 0.8)


func callout(text: String, level: int) -> void:
	_callout.text = text
	_callout.add_theme_color_override("font_color", CALLOUT_COLORS[level % CALLOUT_COLORS.size()])
	_callout.pivot_offset = Vector2(_callout.size.x * 0.5, 45)
	_callout.modulate.a = 1.0
	_callout.scale = Vector2(0.3, 0.3)
	_callout.rotation = -0.12
	# A new callout restarts the pop and the fade (the last one's fade must not cut this one short).
	if _callout_tw:
		_callout_tw.kill()
	_callout_tw = create_tween().set_parallel(true)
	_callout_tw.tween_property(_callout, "scale", Vector2(1.0, 1.0), 0.35).set_trans(Tween.TRANS_ELASTIC).set_ease(Tween.EASE_OUT)
	_callout_tw.tween_property(_callout, "rotation", 0.0, 0.4).set_trans(Tween.TRANS_BACK).set_ease(Tween.EASE_OUT)
	_callout_tw.chain().tween_property(_callout, "modulate:a", 0.0, 0.5).set_delay(1.0)


func toast(text: String) -> void:
	_toast_template = text
	_toast.text = Settings.prompts(text)
	_toast_t = 3.0
	_toast_panel.modulate.a = 1.0
	_toast_panel.offset_left = 0
	_toast_panel.offset_right = 0


func hurt() -> void:
	_hurt.color.a = 0.32
	create_tween().tween_property(_hurt, "color:a", 0.0, 0.45)


func fade(on: bool) -> void:
	create_tween().tween_property(_fade, "color:a", 1.0 if on else 0.0, 0.35)


## items: {id, name, status, desc, enabled}, shown as a grid of tiles on every tab. previews: a
## Node3D (or null) per item, turning on a little stage while its tile has focus; stage is the stage
## camera's distance (0: no stage).
func open_shop(items: Array, wallet: int, tab := 0, tabs: Array = [], previews: Array = [], stage := 0.0, focus_id := "", title := "Candy Shop", helpers := {}) -> void:
	var list := _open_menu(title, "You have %d candy" % wallet, ORANGE)
	_menu_kind = "shop"
	_menu.offset_left = -530
	_menu.offset_right = 530
	if tabs.size() > 1:
		list.add_child(_tab_row(tabs, tab))
	if not helpers.is_empty():
		# Defend Town Hall's Helpers tab: the kids on their stage instead of the item grid.
		_helpers_tab(list, helpers.get("kids", []), helpers.get("info", {}), previews, focus_id)
		return
	# Fit the whole menu on screen: the stage and the tiles share what's left after the title, tabs
	# and close button (about 290 px with margins).
	var screen_h := get_viewport().get_visible_rect().size.y
	var stage_h := 0.0
	var pivot: Node3D = null
	if stage > 0.0:
		stage_h = clampf(screen_h * 0.24, 140.0, 250.0)
		pivot = _preview_stage(list, stage, stage_h)
	const COLS := 3
	const TILE := Vector2(316, 132)
	var scroll := ScrollContainer.new()
	scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
	scroll.follow_focus = true
	var rows_n := int(ceil(items.size() / float(COLS)))
	var room := maxf(TILE.y + 12.0, screen_h - stage_h - 290.0)
	scroll.custom_minimum_size = Vector2(0, minf(rows_n * (TILE.y + 12.0), room))
	list.add_child(scroll)
	var center := CenterContainer.new()
	center.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	scroll.add_child(center)
	var grid := GridContainer.new()
	grid.columns = COLS
	grid.add_theme_constant_override("h_separation", 12)
	grid.add_theme_constant_override("v_separation", 12)
	center.add_child(grid)
	var first: Button = null
	var wanted: Button = null
	var tiles: Array[Button] = []
	for i in items.size():
		var item: Dictionary = items[i]
		var b := _shop_tile(item, TILE, wallet)
		var id: String = item["id"]
		b.pressed.connect(func(): purchase.emit(id))
		grid.add_child(b)
		tiles.append(b)
		var prev: Node3D = previews[i] if i < previews.size() else null
		if pivot and prev:
			prev.visible = false
			pivot.add_child(prev)
		b.focus_entered.connect(func():
			scroll.ensure_control_visible.call_deferred(b)
			if pivot:
				for c in pivot.get_children():
					c.visible = c == prev)
		if id == focus_id:
			wanted = b
		if first == null and not b.disabled:
			first = b
	if first == null and not tiles.is_empty():
		first = tiles[0]
	var close := _finish_menu(list, wanted if wanted else first)
	# Explicit grid navigation: left to itself, focus jumps from the last visible row to the close
	# button below the grid, skipping the rows still scrolled out of view.
	var n := tiles.size()
	for i in n:
		var b := tiles[i]
		var row := floori(i / float(COLS))
		var last_row := floori((n - 1) / float(COLS))
		if i % COLS > 0:
			b.focus_neighbor_left = b.get_path_to(tiles[i - 1])
		if i % COLS < COLS - 1 and i + 1 < n:
			b.focus_neighbor_right = b.get_path_to(tiles[i + 1])
		if row > 0:
			b.focus_neighbor_top = b.get_path_to(tiles[i - COLS])
		var down: Control = close
		if i + COLS < n:
			down = tiles[i + COLS]
		elif row < last_row:
			down = tiles[n - 1] # a short last row: drop to its final tile
		b.focus_neighbor_bottom = b.get_path_to(down)
		b.focus_next = b.get_path_to(tiles[i + 1] if i + 1 < n else close)
		if i > 0:
			b.focus_previous = b.get_path_to(tiles[i - 1])
	if n > 0:
		close.focus_neighbor_top = close.get_path_to(tiles[n - 1])
		close.focus_previous = close.get_path_to(tiles[n - 1])


## One shop tile: the item's name, its price or state, and a line or two about it.
func _shop_tile(item: Dictionary, tile_size: Vector2, wallet: int) -> Button:
	var b := _menu_button()
	b.custom_minimum_size = tile_size
	b.disabled = not bool(item["enabled"])
	b.focus_mode = Control.FOCUS_ALL # unaffordable and locked tiles stay browsable (hints, previews)
	b.mouse_entered.connect(b.grab_focus)
	var v := VBoxContainer.new()
	v.set_anchors_preset(Control.PRESET_FULL_RECT)
	v.offset_left = 16
	v.offset_right = -16
	v.offset_top = 12
	v.offset_bottom = -10
	v.add_theme_constant_override("separation", 4)
	v.mouse_filter = Control.MOUSE_FILTER_IGNORE
	b.add_child(v)
	var title := _display_label(24, CREAM if not b.disabled else Color(0.75, 0.75, 0.85))
	title.text = str(item["name"])
	title.text_overrun_behavior = TextServer.OVERRUN_TRIM_ELLIPSIS
	v.add_child(title)
	var status := str(item["status"])
	var priced := status.ends_with("candy")
	var st := _label(20, ORANGE if (priced and not b.disabled) else (Color(0.6, 0.6, 0.72) if priced or status == "not found yet" or status.begins_with("Unlocks") or status == "coming soon" else TEAL))
	st.text = status
	v.add_child(st)
	if str(item["desc"]) != "":
		var d := _label(15, Color(0.82, 0.82, 1.0, 0.85))
		_prompt(d, str(item["desc"]))
		d.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		d.custom_minimum_size = Vector2(tile_size.x - 32.0, 0)
		d.max_lines_visible = 2
		v.add_child(d)
	return b

## The tab strip: the current tab bright, the others dim, with the bumper hints at the ends.
## With `pick`, a click on a tab calls pick(index).
func _tab_row(tabs: Array, current: int, pick := Callable()) -> Control:
	var row := HBoxContainer.new()
	row.alignment = BoxContainer.ALIGNMENT_CENTER
	row.add_theme_constant_override("separation", 22)
	var lb := _label(18, Color(0.75, 0.75, 0.95, 0.8))
	_prompt(lb, "< {shop_tab_prev}")
	row.add_child(lb)
	for i in tabs.size():
		var t := _display_label(26 if i == current else 22, ORANGE if i == current else Color(0.7, 0.7, 0.85, 0.75))
		t.text = str(tabs[i])
		row.add_child(t)
		if pick.is_valid():
			t.mouse_filter = Control.MOUSE_FILTER_STOP
			t.mouse_default_cursor_shape = Control.CURSOR_POINTING_HAND
			var idx := i
			t.gui_input.connect(func(ev: InputEvent):
				if ev is InputEventMouseButton and ev.pressed and ev.button_index == MOUSE_BUTTON_LEFT:
					pick.call(idx))
	var rb := _label(18, Color(0.75, 0.75, 0.95, 0.8))
	_prompt(rb, "{shop_tab_next} >")
	row.add_child(rb)
	return row


## A small 3D stage in its own world: a turntable pivot, a key light and a camera `dist` away.
func _preview_stage(parent: Control, dist: float, height := 250.0) -> Node3D:
	var box := SubViewportContainer.new()
	box.stretch = true
	box.custom_minimum_size = Vector2(0, height)
	parent.add_child(box)
	var vp := SubViewport.new()
	vp.own_world_3d = true
	vp.transparent_bg = true
	vp.msaa_3d = Viewport.MSAA_4X
	box.add_child(vp)
	var env := WorldEnvironment.new()
	env.environment = Environment.new()
	env.environment.background_mode = Environment.BG_CLEAR_COLOR
	env.environment.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.environment.ambient_light_color = Color(0.55, 0.55, 0.75)
	env.environment.ambient_light_energy = 0.8
	env.environment.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	vp.add_child(env)
	var key := DirectionalLight3D.new()
	key.light_color = Color(1.0, 0.92, 0.82)
	key.light_energy = 1.3
	key.rotation = Vector3(-0.7, 0.6, 0.0)
	vp.add_child(key)
	var cam := Camera3D.new()
	cam.fov = 40.0
	vp.add_child(cam)
	var look := Vector3(0, dist * 0.2, 0)
	cam.position = look + Vector3(0, dist * 0.32, dist)
	cam.look_at_from_position(cam.position, look)
	var pivot := Node3D.new()
	vp.add_child(pivot)
	_preview_pivot = pivot
	return pivot


func open_travel(destinations: Array) -> void:
	var list := _open_menu("Lantern Gate", "Travel to a freed place", TEAL)
	var first: Button = null
	if destinations.is_empty():
		var l := _label(22, CREAM)
		l.text = "No other gates are awake yet.\nFree more neighborhoods and towns to link them."
		list.add_child(l)
	for i in destinations.size():
		var d: Dictionary = destinations[i]
		var b := _menu_button()
		b.text = "%s   (%d m away)%s" % [d["name"], d["distance"], "   All clear!" if d.get("complete", false) else ""]
		var idx := i
		b.pressed.connect(func():
			_close_menu(false)
			travel.emit(idx))
		list.add_child(b)
		if first == null:
			first = b
	_finish_menu(list, first)


# ---------------------------------------------------------------- trailer
const LOGO_PATH := "res://assets/ui/logo.png"
const LOGO_HEIGHT := 380.0
const FONT_PATH := "res://assets/fonts/Fredoka-Variable.ttf"
var _cine_title: Label
var _cine_sub: Label
var _cine_logo: TextureRect
var _logo_tex: Texture2D
var _fonts := {}
## Body text everywhere else: Nunito, a rounded sans that sits well beside Fredoka (warmer than
## the engine's default face) and stays readable small.
const BODY_PATH := "res://assets/fonts/Nunito-Variable.ttf"


## Trailer and screenshot shots: the play HUD goes away.
func cine_mode(on: bool) -> void:
	_set_play_hud(not on)
	_close_menu(false)


## A caption over a trailer shot: a lower-third line, or the big title when there is a subtitle.
func cine_caption(text: String, sub: String, duration: float, top := false) -> void:
	if _cine_title == null:
		_cine_title = _display_label(64, CREAM)
		_cine_title.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
		_cine_title.anchor_left = 0.0
		_cine_title.anchor_right = 1.0
		_root.add_child(_cine_title)
		_cine_sub = _display_label(42, CREAM)
		_cine_sub.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
		_cine_sub.anchor_left = 0.0
		_cine_sub.anchor_right = 1.0
		_root.add_child(_cine_sub)
		_cine_logo = TextureRect.new()
		_cine_logo.texture = _logo()
		_cine_logo.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
		_cine_logo.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_CENTERED
		_cine_logo.mouse_filter = Control.MOUSE_FILTER_IGNORE
		_cine_logo.anchor_left = 0.18
		_cine_logo.anchor_right = 0.82
		_cine_logo.anchor_top = 0.08
		_cine_logo.anchor_bottom = 0.6
		_root.add_child(_cine_logo)
	# The title card is the logo itself; other shots get a lower-third line in the logo's lettering.
	var big := sub != ""
	_cine_title.visible = not big
	_cine_logo.visible = big
	_cine_title.anchor_top = 0.09 if top else 0.8
	_cine_title.anchor_bottom = _cine_title.anchor_top
	_cine_title.offset_top = 0
	_cine_title.offset_bottom = 0
	_cine_title.grow_vertical = Control.GROW_DIRECTION_BOTH
	_cine_sub.anchor_top = 0.62
	_cine_sub.anchor_bottom = 0.62
	_cine_sub.offset_top = 0
	_cine_sub.offset_bottom = 0
	_cine_sub.grow_vertical = Control.GROW_DIRECTION_BOTH
	# Above any menu a shot opens (the shop in the upgrades shot).
	for c: Control in [_cine_title, _cine_sub, _cine_logo]:
		c.z_index = 10
	_cine_title.text = text
	_cine_sub.text = sub
	_cine_title.modulate.a = 0.0
	_cine_sub.modulate.a = 0.0
	_cine_logo.modulate.a = 0.0
	var tw := create_tween()
	tw.tween_interval(0.5 if not big else 1.6)
	if big:
		_cine_logo.pivot_offset = _cine_logo.size * 0.5
		_cine_logo.scale = Vector2(0.85, 0.85)
		tw.tween_property(_cine_logo, "modulate:a", 1.0, 0.7)
		tw.parallel().tween_property(_cine_logo, "scale", Vector2.ONE, 0.9).set_trans(Tween.TRANS_BACK).set_ease(Tween.EASE_OUT)
		tw.tween_property(_cine_sub, "modulate:a", 1.0, 0.8)
	else:
		tw.tween_property(_cine_title, "modulate:a", 1.0, 0.6)
		tw.tween_interval(maxf(0.5, duration - 2.2))
		tw.tween_property(_cine_title, "modulate:a", 0.0, 0.5)


## The logo (title screen and trailer title card).
func _logo() -> Texture2D:
	if _logo_tex == null:
		if ResourceLoader.exists(LOGO_PATH):
			_logo_tex = load(LOGO_PATH)
		else:
			var img := Image.load_from_file(ProjectSettings.globalize_path(LOGO_PATH))
			if img:
				_logo_tex = ImageTexture.create_from_image(img)
	return _logo_tex


## Lettering to match the logo: chunky rounded Fredoka in bold, a thick plum outline and a soft
## purple glow under it.
func _display_label(size: int, color: Color) -> Label:
	var l := _label(size, color)
	var f := _display_font()
	if f:
		l.add_theme_font_override("font", f)
	l.add_theme_color_override("font_outline_color", Color(0.17, 0.06, 0.3))
	l.add_theme_constant_override("outline_size", maxi(8, int(size * 0.3)))
	l.add_theme_color_override("font_shadow_color", Color(0.5, 0.25, 0.95, 0.6))
	l.add_theme_constant_override("shadow_offset_x", 0)
	l.add_theme_constant_override("shadow_offset_y", maxi(3, int(size * 0.08)))
	l.add_theme_constant_override("shadow_outline_size", maxi(10, int(size * 0.34)))
	return l


## Headers, titles and announcements: Fredoka, the logo's chunky rounded lettering.
func _display_font() -> Font:
	return _font(FONT_PATH, 650)


## A font at a weight (both faces are variable fonts), loaded once.
func _font(path: String, weight: int) -> Font:
	var key := "%s@%d" % [path, weight]
	if _fonts.has(key):
		return _fonts[key]
	var base: Font = null
	if ResourceLoader.exists(path):
		base = load(path)
	else:
		var ff := FontFile.new()
		if ff.load_dynamic_font(ProjectSettings.globalize_path(path)) == OK:
			base = ff
	var fv: FontVariation = null
	if base:
		fv = FontVariation.new()
		fv.base_font = base
		fv.variation_opentype = {TextServerManager.get_primary_interface().name_to_tag("wght"): weight}
	_fonts[key] = fv
	return fv


# ---------------------------------------------------------------- main menu and pause
## The title screen over the live world: the game's name, the two modes as big cards, and quit.
func show_main_menu(focus_id := "") -> void:
	_close_menu(false)
	_set_play_hud(false)
	_menu_kind = "main"
	var screen := Control.new()
	screen.set_anchors_preset(Control.PRESET_FULL_RECT)
	_root.add_child(screen)
	_menu = screen
	# A soft night vignette so the text reads over the world.
	var shade := TextureRect.new()
	shade.set_anchors_preset(Control.PRESET_FULL_RECT)
	shade.texture = _vignette_texture()
	shade.stretch_mode = TextureRect.STRETCH_SCALE
	shade.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
	shade.mouse_filter = Control.MOUSE_FILTER_IGNORE
	screen.add_child(shade)
	var col := VBoxContainer.new()
	col.set_anchors_preset(Control.PRESET_FULL_RECT)
	col.alignment = BoxContainer.ALIGNMENT_CENTER
	col.add_theme_constant_override("separation", 18)
	screen.add_child(col)
	var title := TextureRect.new()
	title.texture = _logo()
	title.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
	title.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_CENTERED
	title.custom_minimum_size = Vector2(0, LOGO_HEIGHT)
	title.mouse_filter = Control.MOUSE_FILTER_IGNORE
	col.add_child(title)
	var sub := _display_label(32, CREAM)
	sub.text = "A Halloween night adventure"
	sub.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	col.add_child(sub)
	var gap := Control.new()
	gap.custom_minimum_size = Vector2(0, 36)
	col.add_child(gap)
	var cards := HBoxContainer.new()
	cards.alignment = BoxContainer.ALIGNMENT_CENTER
	cards.add_theme_constant_override("separation", 48)
	col.add_child(cards)
	var treat := _mode_card("Trick or Treat", "A cozy candy hunt. No monsters, no thorns:\njust doorbells, treats and trampolines.", _candy_image(), ORANGE, 0)
	var save := _mode_card("Save the Town", "Monsters have overrun the neighborhoods.\nDestroy their nests and free every town!", _moon_image(), Color(0.7, 0.55, 1.0), 1)
	cards.add_child(treat)
	cards.add_child(save)
	var card_row: Array[Button] = [treat, save]
	var defend: Button = null
	if DEFEND_ENABLED:
		# The Defend card's own line: a night waiting to be continued, or the best wave so far.
		var dinfo := _defend_info()
		var dline := ""
		var dsave: Dictionary = dinfo.get("save", {})
		var dbest := 0
		for b in dinfo.get("best", []):
			dbest = maxi(dbest, int(b))
		if not dsave.is_empty():
			dline = "A night is waiting: wave %d" % int(dsave.get("wave", 1))
		elif dbest > 0:
			dline = "Best: wave %d%s" % [dbest, "   Endless unlocked!" if bool(dinfo.get("won", false)) else ""]
		defend = _mode_card("Defend Town Hall", "Monsters are marching on the Town Hall.\nBuild traps, hire friends, hold the line!", _hall_image(), DEFEND_GOLD, 2, dline)
		cards.add_child(defend)
		card_row.append(defend)
	for i in card_row.size():
		var c: Button = card_row[i]
		c.focus_neighbor_left = c.get_path_to(card_row[i - 1] if i > 0 else c)
		c.focus_neighbor_right = c.get_path_to(card_row[i + 1] if i + 1 < card_row.size() else c)
	var gap2 := Control.new()
	gap2.custom_minimum_size = Vector2(0, 26)
	col.add_child(gap2)
	# Continue (the newest save), Load game, Options and Quit in a row under the cards.
	var row := HBoxContainer.new()
	row.alignment = BoxContainer.ALIGNMENT_CENTER
	row.add_theme_constant_override("separation", 20)
	col.add_child(row)
	var latest := Saves.latest()
	var buttons: Array[Button] = []
	for entry in [["continue", "Continue"], ["load", "Load game"], ["options", "Options"], ["quit", "Quit game"]]:
		var id: String = entry[0]
		if id == "continue" and latest == "":
			continue
		var b := _menu_button()
		b.text = entry[1]
		b.alignment = HORIZONTAL_ALIGNMENT_CENTER
		b.custom_minimum_size = Vector2(230, 0)
		b.mouse_entered.connect(b.grab_focus)
		b.set_meta("id", id)
		row.add_child(b)
		buttons.append(b)
		match id:
			"continue":
				b.pressed.connect(func():
					_load_from = "main" # (a refused save comes back to this menu)
					_load_and_play(latest))
			"load":
				b.disabled = not Saves.any_save() # (older versions' saves too: listed, marked, refused kindly)
				b.focus_mode = Control.FOCUS_NONE if b.disabled else Control.FOCUS_ALL
				b.pressed.connect(func(): open_load("main"))
			"options":
				b.pressed.connect(func(): open_options("main"))
			"quit":
				b.pressed.connect(func(): get_tree().quit())
	var nav := buttons.filter(func(b: Button) -> bool: return not b.disabled)
	# The row under the cards: up goes to the card above (by thirds), each card's down to the button below it.
	for i in nav.size():
		var b: Button = nav[i]
		b.focus_neighbor_top = b.get_path_to(card_row[clampi(i * card_row.size() / nav.size(), 0, card_row.size() - 1)])
		b.focus_neighbor_bottom = b.get_path_to(b)
		b.focus_neighbor_left = b.get_path_to(nav[i - 1] if i > 0 else b)
		b.focus_neighbor_right = b.get_path_to(nav[i + 1] if i + 1 < nav.size() else b)
	for i in card_row.size():
		var c: Button = card_row[i]
		c.focus_neighbor_bottom = c.get_path_to(nav[clampi(int(round(float(i) * float(nav.size() - 1) / float(card_row.size() - 1))), 0, nav.size() - 1)])
	var help := _label(18, Color(0.8, 0.82, 1.0, 0.8))
	_prompt(help, func() -> String:
		if Settings.prompt_style() == "kb":
			return "Choose with the arrow keys or the mouse, then Enter"
		return "Choose with the stick, then %s" % Settings.pad_label("ui_accept"))
	help.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	col.add_child(help)
	var focus: Button = treat
	if focus_id == "" and latest != "":
		focus_id = "continue" # picking up where you left off is the likely choice
	for b: Button in nav:
		if b.get_meta("id", "") == focus_id:
			focus = b
	if focus_id == "defend" and defend != null:
		focus = defend # (back from the Defend card's night setup)
	focus.grab_focus()
	_menu_opened_frame = Engine.get_process_frames()
	# Ease in, then let the title float gently.
	screen.modulate.a = 0.0
	create_tween().tween_property(screen, "modulate:a", 1.0, 0.8)
	title.resized.connect(func(): title.pivot_offset = title.size * 0.5)
	var bob := title.create_tween().set_loops() # bound to the logo, so it ends when the menu closes
	bob.tween_property(title, "scale", Vector2(1.025, 1.025), 1.8).set_trans(Tween.TRANS_SINE).set_ease(Tween.EASE_IN_OUT)
	bob.tween_property(title, "scale", Vector2.ONE, 1.8).set_trans(Tween.TRANS_SINE).set_ease(Tween.EASE_IN_OUT)


## A big mode card: icon, name and a short pitch; it lifts and glows while focused.
func _mode_card(title: String, pitch: String, icon: Image, accent: Color, mode: int, extra := "") -> Button:
	var b := Button.new()
	b.custom_minimum_size = Vector2(470, 300)
	b.add_theme_stylebox_override("normal", _box(Color(accent, 0.55), 30, Color(0.07, 0.06, 0.18, 0.88)))
	b.add_theme_stylebox_override("hover", _box(accent, 30, Color(0.14, 0.1, 0.28, 0.94)))
	b.add_theme_stylebox_override("focus", _box(accent, 30, Color(0.16, 0.11, 0.3, 0.96)))
	b.add_theme_stylebox_override("pressed", _box(TEAL, 30, Color(0.12, 0.2, 0.28, 0.96)))
	var v := VBoxContainer.new()
	v.set_anchors_preset(Control.PRESET_FULL_RECT)
	v.alignment = BoxContainer.ALIGNMENT_CENTER
	v.add_theme_constant_override("separation", 12)
	v.mouse_filter = Control.MOUSE_FILTER_IGNORE
	b.add_child(v)
	var ic := _icon(icon, 88)
	ic.mouse_filter = Control.MOUSE_FILTER_IGNORE
	ic.size_flags_horizontal = Control.SIZE_SHRINK_CENTER
	v.add_child(ic)
	var t := _display_label(44, accent)
	t.text = title
	t.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	t.add_theme_constant_override("outline_size", 10)
	v.add_child(t)
	var p := _label(20, CREAM)
	p.text = pitch
	p.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	v.add_child(p)
	if extra != "":
		var e := _label(18, accent)
		e.text = extra
		e.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
		v.add_child(e)
	b.pivot_offset = b.custom_minimum_size * 0.5
	b.focus_entered.connect(func():
		create_tween().tween_property(b, "scale", Vector2(1.06, 1.06), 0.15).set_trans(Tween.TRANS_BACK).set_ease(Tween.EASE_OUT))
	b.focus_exited.connect(func(): create_tween().tween_property(b, "scale", Vector2.ONE, 0.15))
	b.mouse_entered.connect(b.grab_focus)
	if mode == 2:
		b.pressed.connect(_defend_menu) # Defend Town Hall: the night's setup first (Continue, difficulty, Endless)
		return b
	b.pressed.connect(func():
		_close_menu(false)
		_set_play_hud(true)
		Saves.new_game()
		start_mode.emit(mode))
	return b


func _vignette_texture() -> Texture2D:
	var g := Gradient.new()
	g.offsets = PackedFloat32Array([0.0, 0.55, 1.0])
	g.colors = PackedColorArray([Color(0.03, 0.02, 0.1, 0.25), Color(0.03, 0.02, 0.1, 0.45), Color(0.02, 0.01, 0.08, 0.85)])
	var t := GradientTexture2D.new()
	t.gradient = g
	t.fill = GradientTexture2D.FILL_RADIAL
	t.fill_from = Vector2(0.5, 0.45)
	t.fill_to = Vector2(1.1, 1.1)
	t.width = 256
	t.height = 256
	return t


## The pause menu (Esc / Back): the night stands still underneath.
func open_pause(focus_id := "resume", remember_frame := true) -> void:
	if _menu == null and remember_frame:
		Saves.remember_frame() # the moment play stopped, for a save's thumbnail
	var list := _open_menu("Paused", "", Color(0.7, 0.55, 1.0))
	_menu_kind = "pause"
	_menu.offset_left = -270
	_menu.offset_right = 270
	var focus: Button = null
	for entry in [["resume", "Resume"], ["photo", "Photo mode"], ["save", "Save game"], ["load", "Load game"], ["options", "Options"], ["new_night", "New night"], ["main_menu", "Main menu"], ["quit", "Quit game"]]:
		var b := _menu_button()
		b.text = entry[1]
		b.alignment = HORIZONTAL_ALIGNMENT_CENTER
		var id: String = entry[0]
		# These screens open over the pause (the night stays paused underneath).
		if id == "save":
			b.disabled = not Saves.can_save()
			b.focus_mode = Control.FOCUS_NONE if b.disabled else Control.FOCUS_ALL
			b.pressed.connect(func(): open_save())
		elif id == "load":
			b.disabled = not Saves.any_save()
			b.focus_mode = Control.FOCUS_NONE if b.disabled else Control.FOCUS_ALL
			b.pressed.connect(func(): open_load("pause"))
		elif id == "options":
			b.pressed.connect(func(): open_options("pause"))
		elif id == "photo":
			b.pressed.connect(_start_photo_mode)
		elif id == "main_menu" or id == "quit":
			b.pressed.connect(func():
				Saves.save_slot("autosave", "Autosave") # leaving the night: keep it
				_close_menu(false)
				pause_choice.emit(id))
		else:
			b.pressed.connect(func():
				_close_menu(false)
				pause_choice.emit(id))
		b.mouse_entered.connect(b.grab_focus)
		list.add_child(b)
		if id == focus_id or focus == null:
			focus = b
	focus.grab_focus()
	_menu_opened_frame = Engine.get_process_frames()


func _set_play_hud(on: bool) -> void:
	for c in [_candy_panel, _area_panel, _hint, _toast_panel]:
		if c:
			c.visible = on
	if _defend_panel:
		_area_panel.visible = on and not _defend_on # (Defend Town Hall: its own panel instead of the area goals)
		_defend_panel.visible = on and _defend_on
	if _roster_panel:
		_roster_panel.visible = on and _roster_on
	# No controls line in trailer and screenshot runs (scripted): it clutters the gameplay clips.
	_hint.visible = on and bool(Settings.get_value("gameplay", "hint")) and not Settings.scripted
	if on:
		_hint_t = 10.0
		_hint.modulate.a = 1.0


# ---------------------------------------------------------------- options
## From the title screen or the pause menu: tabs of settings (scripts/settings.gd applies and saves
## them). Rows change with left / right (or a click); the Controls tab also rebinds keys and buttons.
const OPTION_TABS := ["Gameplay", "Controls", "Display", "Graphics", "Audio"]
const TAB_SECTION := {"Gameplay": "gameplay", "Controls": "controls", "Display": "display", "Graphics": "graphics", "Audio": "audio"}
var _options_from := "" # "main" or "pause": where Back goes
var _options_tab := 0
var _options_desc: Label
var _desc_src := ""
var _row_refresh: Array[Callable] = []
var _capture := {} # a rebind waiting for its key or button: {action, kind, button, t}
var _capture_end_frame := -1
var _hold_dir := 0
var _hold_t := 0.0
var _photo_mode: Node


func open_options(from: String) -> void:
	_options_from = from
	_options_tab = 0
	_build_options()


func _build_options() -> void:
	var tab: String = OPTION_TABS[_options_tab]
	_capture = {}
	var list := _open_menu("Options", "", Color(0.7, 0.55, 1.0))
	_menu_kind = "options"
	_menu.offset_left = -640
	_menu.offset_right = 640
	list.get_child(1).visible = false # no subtitle
	_row_refresh.clear()
	list.add_child(_tab_row(OPTION_TABS, _options_tab, func(i: int):
		_options_tab = i
		_build_options()))
	var screen_h := get_viewport().get_visible_rect().size.y
	var scroll := ScrollContainer.new()
	scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
	scroll.follow_focus = true
	scroll.custom_minimum_size = Vector2(0, clampf(screen_h - 400.0, 260.0, 640.0))
	list.add_child(scroll)
	var box := VBoxContainer.new()
	box.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	box.add_theme_constant_override("separation", 8)
	scroll.add_child(_scroll_gutter(scroll, box))
	# Each entry: [left control, right control or null], for the explicit focus wiring below.
	var nav: Array = []
	for row: Dictionary in Settings.rows(tab):
		var b := _option_row(row)
		box.add_child(b)
		nav.append([b, null])
	if tab == "Controls":
		var head := HBoxContainer.new()
		head.add_theme_constant_override("separation", 12)
		var head_gap := Control.new()
		head_gap.custom_minimum_size = Vector2(8, 58)
		head.add_child(head_gap)
		var t := _display_label(26, ORANGE)
		t.text = "Bindings"
		t.vertical_alignment = VERTICAL_ALIGNMENT_BOTTOM
		t.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		head.add_child(t)
		for col_name: String in ["Keyboard / mouse", "Gamepad"]:
			var c := _label(18, Color(0.8, 0.8, 1.0, 0.85))
			c.text = col_name
			c.custom_minimum_size = Vector2(280, 0)
			c.size_flags_vertical = Control.SIZE_SHRINK_END
			c.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
			c.vertical_alignment = VERTICAL_ALIGNMENT_BOTTOM
			head.add_child(c)
		box.add_child(head)
		for r: Array in Settings.REBIND:
			if not DEFEND_ENABLED and r[0] in DEFEND_ONLY_ACTIONS:
				continue # (Defend Town Hall is hidden from this build)
			var h := HBoxContainer.new()
			h.add_theme_constant_override("separation", 12)
			var inset := Control.new()
			inset.custom_minimum_size = Vector2(8, 0) # with the separation: an option row's name inset
			h.add_child(inset)
			var name := _label(21, CREAM)
			name.text = r[1]
			name.size_flags_horizontal = Control.SIZE_EXPAND_FILL
			name.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
			h.add_child(name)
			var kb := _bind_button(r[0], "kb", r[2])
			var pad := _bind_button(r[0], "pad", r[3])
			h.add_child(kb)
			h.add_child(pad)
			box.add_child(h)
			nav.append([kb, pad if r[3] else null])
	_options_desc = _label(18, Color(0.85, 0.85, 1.0, 0.9))
	_options_desc.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_options_desc.custom_minimum_size = Vector2(0, 56)
	_options_desc.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
	list.add_child(_options_desc)
	var bottom := HBoxContainer.new()
	bottom.alignment = BoxContainer.ALIGNMENT_CENTER
	bottom.add_theme_constant_override("separation", 24)
	list.add_child(bottom)
	var reset := _menu_button()
	reset.text = "Reset %s to defaults" % tab.to_lower()
	var back := _menu_button()
	_prompt(back, "Back  ({ui_cancel})")
	for b: Button in [reset, back]:
		b.alignment = HORIZONTAL_ALIGNMENT_CENTER
		b.custom_minimum_size = Vector2(320, 0)
		b.mouse_entered.connect(b.grab_focus)
		bottom.add_child(b)
	reset.pressed.connect(func():
		Settings.reset_section(TAB_SECTION[tab])
		_build_options())
	back.pressed.connect(_options_back)
	reset.focus_entered.connect(func(): _set_desc("Puts every %s setting back the way the game starts." % tab.to_lower()))
	back.focus_entered.connect(func(): _set_desc(""))
	reset.focus_neighbor_right = reset.get_path_to(back)
	back.focus_neighbor_left = back.get_path_to(reset)
	# Explicit focus: straight down the rows (never jumping to the buttons past rows still scrolled
	# out of view), left / right only between the two binding columns.
	for i in nav.size():
		var a: Control = nav[i][0]
		var p: Control = nav[i][1]
		var up: Array = nav[i - 1] if i > 0 else []
		var down: Array = nav[i + 1] if i + 1 < nav.size() else []
		for c: Control in ([a, p] if p else [a]):
			var right_col := c == p
			var up_c: Control = (up[1] if right_col and up[1] else up[0]) if not up.is_empty() else c
			var down_c: Control = ((down[1] if right_col and down[1] else down[0]) if not down.is_empty() else (back if right_col else reset))
			c.focus_neighbor_top = c.get_path_to(up_c)
			c.focus_neighbor_bottom = c.get_path_to(down_c)
		if p:
			a.focus_neighbor_right = a.get_path_to(p)
			p.focus_neighbor_left = p.get_path_to(a)
			p.focus_neighbor_right = p.get_path_to(p)
		if not p:
			a.focus_neighbor_right = a.get_path_to(a) # left / right change the value instead
		a.focus_neighbor_left = a.get_path_to(a)
	if not nav.is_empty():
		var last: Array = nav[nav.size() - 1]
		reset.focus_neighbor_top = reset.get_path_to(last[0])
		back.focus_neighbor_top = back.get_path_to(last[1] if last[1] else last[0])
		(nav[0][0] as Control).grab_focus()
	else:
		back.grab_focus()
	_menu_opened_frame = Engine.get_process_frames()


func _start_photo_mode() -> void:
	_close_menu(false)
	_root.hide()
	_photo_mode = preload("res://scripts/photo_mode.gd").new()
	add_child(_photo_mode)
	_photo_mode.finished.connect(_finish_photo_mode)
	_photo_mode.start()


func _set_photo_hud_visible(on: bool) -> void:
	_root.visible = on


func _finish_photo_mode(return_to_pause: bool) -> void:
	_photo_mode = null
	_root.show()
	if return_to_pause:
		open_pause("photo", false)


## A setting row: its name on the left, the value (with a bar for sliders) between arrows on the right.
func _option_row(row: Dictionary) -> Button:
	var b := _menu_button()
	b.custom_minimum_size = Vector2(0, 56)
	var h := HBoxContainer.new()
	h.set_anchors_preset(Control.PRESET_FULL_RECT)
	h.offset_left = 20
	h.offset_right = -16
	h.add_theme_constant_override("separation", 12)
	h.mouse_filter = Control.MOUSE_FILTER_IGNORE
	b.add_child(h)
	var name := _label(22, CREAM)
	name.text = str(row["label"])
	name.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	name.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
	h.add_child(name)
	var left := _label(26, ORANGE)
	left.text = "<"
	left.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
	h.add_child(left)
	var mid := VBoxContainer.new()
	mid.custom_minimum_size = Vector2(340, 0)
	mid.alignment = BoxContainer.ALIGNMENT_CENTER
	mid.mouse_filter = Control.MOUSE_FILTER_IGNORE
	h.add_child(mid)
	var val := _label(22, Color(1.0, 0.92, 0.65))
	val.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	mid.add_child(val)
	var slider := row.has("min")
	var bar: ProgressBar = null
	if slider:
		bar = ProgressBar.new()
		bar.show_percentage = false
		bar.min_value = float(row["min"])
		bar.max_value = float(row["max"])
		bar.step = 0.0
		bar.custom_minimum_size = Vector2(260, 8)
		bar.size_flags_horizontal = Control.SIZE_SHRINK_CENTER
		bar.mouse_filter = Control.MOUSE_FILTER_IGNORE
		var bg := StyleBoxFlat.new()
		bg.bg_color = Color(0.2, 0.18, 0.36)
		bg.set_corner_radius_all(4)
		var fill := StyleBoxFlat.new()
		fill.bg_color = ORANGE
		fill.set_corner_radius_all(4)
		bar.add_theme_stylebox_override("background", bg)
		bar.add_theme_stylebox_override("fill", fill)
		mid.add_child(bar)
	var right := _label(26, ORANGE)
	right.text = ">"
	right.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
	h.add_child(right)
	var section: String = row["section"]
	var key: String = row["key"]
	var refresh := func():
		var v: Variant = Settings.get_value(section, key)
		if slider:
			var shown := float(v) * float(row["scale"])
			var fmt: String = row["fmt"]
			val.text = fmt % roundi(shown) if fmt.contains("%d") else fmt % shown
			bar.value = float(v)
		else:
			var i: int = (row["values"] as Array).find(v)
			val.text = str(row["labels"][i]) if i >= 0 else str(v)
	var step := func(dir: int):
		var v: Variant = Settings.get_value(section, key)
		if slider:
			var st := float(row["step"])
			var nv := clampf(snappedf(float(v) + dir * st, st), float(row["min"]), float(row["max"]))
			if is_equal_approx(nv, float(v)):
				return
			Settings.set_value(section, key, roundi(nv) if Settings.DEFAULTS[section][key] is int else nv)
		else:
			var vals: Array = row["values"]
			var i := vals.find(v)
			Settings.set_value(section, key, vals[posmod((i if i >= 0 else 0) + dir, vals.size())])
		_refresh_option_rows()
	b.set_meta("step", step)
	if slider:
		b.set_meta("slider", true)
	_row_refresh.append(refresh)
	refresh.call()
	b.focus_entered.connect(func(): _set_desc(str(row["desc"])))
	b.mouse_entered.connect(b.grab_focus)
	b.gui_input.connect(func(ev: InputEvent):
		if ev is InputEventMouseButton and ev.pressed and ev.button_index == MOUSE_BUTTON_LEFT:
			step.call(-1 if left.get_global_rect().grow(16).has_point(ev.global_position) else 1)
			b.accept_event())
	return b


## One binding: the action's key (or mouse button) or gamepad button; press it, then the new one.
func _bind_button(action: String, kind: String, enabled: bool) -> Button:
	var b := _menu_button()
	b.custom_minimum_size = Vector2(280, 48)
	b.alignment = HORIZONTAL_ALIGNMENT_CENTER
	var refresh := func():
		if not enabled:
			b.text = "Left stick" if action.begins_with("move") else "Right stick"
		elif not _capture.is_empty() and _capture["button"] == b:
			b.text = "Press a key or mouse button..." if kind == "kb" else "Press a button..."
		else:
			b.text = Settings.key_label(action, true) if kind == "kb" else Settings.pad_label(action)
	_row_refresh.append(refresh)
	refresh.call()
	if not enabled:
		b.disabled = true
		b.focus_mode = Control.FOCUS_NONE
		return b
	b.pressed.connect(func():
		_capture = {"action": action, "kind": kind, "button": b, "t": 5.0}
		_set_desc("Press the new key or mouse button (Esc cancels)." if kind == "kb" else "Press the new button or trigger (wait 5 seconds to cancel{kb:, or press Esc|pad:}).")
		_refresh_option_rows())
	b.mouse_entered.connect(b.grab_focus)
	b.focus_entered.connect(func():
		_set_desc("Select to change. %s" % ("Keys and mouse buttons both work." if kind == "kb" else "Buttons and triggers both work.")))
	return b


func _refresh_option_rows() -> void:
	for r in _row_refresh:
		r.call()
	if _options_desc and is_instance_valid(_options_desc):
		_options_desc.text = Settings.prompts(_desc_src)


## The Options help line (templates with prompts and {kb:...|pad:...} choices, kept current).
func _set_desc(src: String) -> void:
	_desc_src = src
	if _options_desc:
		_options_desc.text = Settings.prompts(src)


func _end_capture() -> void:
	var b: Button = _capture.get("button")
	_capture = {}
	_capture_end_frame = Engine.get_process_frames()
	_refresh_option_rows()
	if is_instance_valid(b):
		b.grab_focus()


func _options_back() -> void:
	_capture = {}
	if _options_from == "main":
		show_main_menu("options")
	else:
		open_pause("options")


## A rebind takes the very next key / mouse button (keyboard column) or button / trigger (gamepad).
## (Ctrl+Alt+D, any time, toggles Defend Town Hall's dev menu first.)
func _input(event: InputEvent) -> void:
	if event is InputEventKey and _capture.is_empty():
		var dk := event as InputEventKey
		var code := dk.physical_keycode if dk.physical_keycode != KEY_NONE else dk.keycode
		if DEFEND_ENABLED and dk.pressed and not dk.echo and dk.ctrl_pressed and dk.alt_pressed and code == KEY_D:
			get_viewport().set_input_as_handled()
			_toggle_dev()
			return
	if _capture.is_empty() or event is InputEventMouseMotion:
		return
	get_viewport().set_input_as_handled() # nothing else (menu navigation) sees it
	var kind: String = _capture["kind"]
	var action: String = _capture["action"]
	var bind: InputEvent = null
	var cancel := false
	if event is InputEventKey:
		var k := event as InputEventKey
		if not k.pressed or k.echo:
			return
		if k.keycode == KEY_ESCAPE and not (kind == "kb" and action == "pause"):
			cancel = true
		elif kind == "kb":
			var nk := InputEventKey.new()
			nk.physical_keycode = k.physical_keycode if k.physical_keycode != KEY_NONE else k.keycode
			bind = nk
	elif event is InputEventMouseButton:
		var mb := event as InputEventMouseButton
		if kind == "kb" and mb.pressed and mb.button_index in [MOUSE_BUTTON_LEFT, MOUSE_BUTTON_RIGHT, MOUSE_BUTTON_MIDDLE, MOUSE_BUTTON_XBUTTON1, MOUSE_BUTTON_XBUTTON2]:
			var nm := InputEventMouseButton.new()
			nm.button_index = mb.button_index
			bind = nm
	elif event is InputEventJoypadButton:
		if not event.is_pressed():
			return
		if kind == "pad":
			var nb := InputEventJoypadButton.new()
			nb.button_index = (event as InputEventJoypadButton).button_index
			bind = nb
		else:
			cancel = true
	elif event is InputEventJoypadMotion and kind == "pad":
		var jm := event as InputEventJoypadMotion
		if (jm.axis == JOY_AXIS_TRIGGER_LEFT or jm.axis == JOY_AXIS_TRIGGER_RIGHT) and jm.axis_value > 0.6:
			var na := InputEventJoypadMotion.new()
			na.axis = jm.axis
			na.axis_value = 1.0
			bind = na
	if bind:
		Settings.set_binding(action, kind, bind)
	if bind or cancel:
		_end_capture()


# ---------------------------------------------------------------- save and load
## The save screens (scripts/saves.gd keeps the files): Save game from the pause menu (pick a slot,
## then name it), Load game from the title screen or the pause menu, a delete button per save and
## a confirm step before anything is lost.
var _menu_back := Callable() # what Back / Esc / B does on the save, load, name and confirm screens
var _load_from := ""
const SLOT_ROW_H := 148.0


func open_save(focus_id := "") -> void:
	var infos := []
	for id: String in Saves.slot_ids():
		if id != "autosave":
			infos.append(Saves.info(id))
	_slot_list("Save game", "Pick a slot for this night.", ORANGE, infos, func(info: Dictionary): _save_form(info),
		func(): open_pause("save"), focus_id, func(): open_save())


func open_load(from: String, focus_id := "") -> void:
	_load_from = from
	var infos := []
	for id: String in Saves.slot_ids():
		if Saves.has_save(id):
			infos.append(Saves.info(id))
	infos.sort_custom(func(a: Dictionary, b: Dictionary) -> bool: return float(a["time"]) > float(b["time"]))
	var back := func():
		if from == "main":
			show_main_menu("load")
		else:
			open_pause("load")
	var pick := func(info: Dictionary):
		if from == "main":
			_load_and_play(str(info["id"]))
		else:
			_confirm("Load this save?", "\"%s\"\nAnything since your last save will be lost." % info["name"], "Load", true,
				func(): _load_and_play(str(info["id"])), func(): open_load(from, str(info["id"])))
	_slot_list("Load game", "Newest first.", TEAL, infos, pick, back, focus_id, func(): open_load(from))
	if infos.is_empty():
		back.call()


func _load_and_play(id: String) -> void:
	var name := str(Saves.info(id).get("name", ""))
	_close_menu(false)
	_menu_kind = ""
	_menu_back = Callable()
	if Saves.load_slot(id):
		_set_play_hud(true)
		toast("Loaded \"%s\"" % name)
		return
	# An older version's save (the world it was made in has changed) gets its own, friendlier message.
	var why := "That save is from an older version of the game, so it can't be loaded. Start a new night!" if Saves.last_error == "outdated" else "That save couldn't be loaded."
	if _load_from == "main":
		show_main_menu("load")
	else:
		open_pause("load")
	toast(why)


## Name the save (the slot's old name, or the place the kid is in), then save.
func _save_form(info: Dictionary) -> void:
	var id: String = info["id"]
	var overwrite := not bool(info["empty"])
	var list := _open_menu("Save game", ("Replaces \"%s\" in %s." % [info["name"], Saves.slot_label(id)]) if overwrite else Saves.slot_label(id), ORANGE)
	_menu_kind = "sub"
	_menu_back = func(): open_save(id)
	var l := _label(20, Color(0.85, 0.85, 1.0, 0.9))
	l.text = "Name"
	list.add_child(l)
	var edit := LineEdit.new()
	edit.max_length = 40
	edit.text = str(info["name"]) if overwrite else (_area_name.text if _area_name.text != "" else Saves.slot_label(id))
	edit.add_theme_font_size_override("font_size", 24)
	edit.add_theme_stylebox_override("normal", _box(Color(0.4, 0.4, 0.7), 14, Color(0.1, 0.1, 0.22, 0.95)))
	edit.add_theme_stylebox_override("focus", _box(ORANGE, 14, Color(0.14, 0.12, 0.28, 0.95)))
	edit.add_theme_color_override("font_color", CREAM)
	edit.custom_minimum_size = Vector2(0, 54)
	edit.select_all_on_focus = true
	list.add_child(edit)
	var gap := Control.new()
	gap.custom_minimum_size = Vector2(0, 8)
	list.add_child(gap)
	var row := HBoxContainer.new()
	row.alignment = BoxContainer.ALIGNMENT_CENTER
	row.add_theme_constant_override("separation", 20)
	list.add_child(row)
	var ok := _menu_button()
	ok.text = "Overwrite" if overwrite else "Save"
	var cancel := _menu_button()
	_prompt(cancel, "Cancel  ({ui_cancel})")
	for b: Button in [ok, cancel]:
		b.alignment = HORIZONTAL_ALIGNMENT_CENTER
		b.custom_minimum_size = Vector2(250, 0)
		b.mouse_entered.connect(b.grab_focus)
		row.add_child(b)
	var do_save := func(_t := ""):
		if Saves.save_slot(id, edit.text):
			open_pause("resume")
			toast("Game saved")
		else:
			open_save(id)
			toast("Couldn't save the game.")
	ok.pressed.connect(do_save)
	edit.text_submitted.connect(do_save)
	cancel.pressed.connect(_menu_back)
	edit.focus_neighbor_bottom = edit.get_path_to(ok)
	ok.focus_neighbor_top = ok.get_path_to(edit)
	cancel.focus_neighbor_top = cancel.get_path_to(edit)
	ok.focus_neighbor_right = ok.get_path_to(cancel)
	cancel.focus_neighbor_left = cancel.get_path_to(ok)
	# Typing on a keyboard starts in the name; on a gamepad, on Save (the name is already filled in).
	if Settings.prompt_style() == "kb":
		edit.grab_focus()
		edit.caret_column = edit.text.length()
	else:
		ok.grab_focus()
	_menu_opened_frame = Engine.get_process_frames()


## A yes / no question. `focus_yes` false puts the cursor on No (for deleting).
func _confirm(title: String, text: String, yes: String, focus_yes: bool, on_yes: Callable, on_no: Callable) -> void:
	var list := _open_menu(title, text, Color(1.0, 0.6, 0.5) if not focus_yes else TEAL)
	_menu_kind = "sub"
	_menu_back = on_no
	_menu.offset_left = -360
	_menu.offset_right = 360
	var row := HBoxContainer.new()
	row.alignment = BoxContainer.ALIGNMENT_CENTER
	row.add_theme_constant_override("separation", 20)
	list.add_child(row)
	var y := _menu_button()
	y.text = yes
	var n := _menu_button()
	_prompt(n, "Cancel  ({ui_cancel})")
	for b: Button in [y, n]:
		b.alignment = HORIZONTAL_ALIGNMENT_CENTER
		b.custom_minimum_size = Vector2(250, 0)
		b.mouse_entered.connect(b.grab_focus)
		row.add_child(b)
	y.pressed.connect(on_yes)
	n.pressed.connect(on_no)
	y.focus_neighbor_right = y.get_path_to(n)
	n.focus_neighbor_left = n.get_path_to(y)
	(y if focus_yes else n).grab_focus()
	_menu_opened_frame = Engine.get_process_frames()


## A list of save slots: a big button per slot (thumbnail and summary) with Delete beside it.
func _slot_list(title: String, sub: String, border: Color, infos: Array, on_pick: Callable, back: Callable, focus_id: String, reopen: Callable) -> void:
	var list := _open_menu(title, sub, border)
	_menu_kind = "sub"
	_menu_back = back
	_menu.offset_left = -600
	_menu.offset_right = 600
	var screen_h := get_viewport().get_visible_rect().size.y
	var scroll := ScrollContainer.new()
	scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
	scroll.follow_focus = true
	# Whole rows only (no sliver of a half-hidden slot above the Back button).
	var fit := maxi(1, floori((clampf(screen_h - 330.0, 280.0, 760.0) + 12.0) / (SLOT_ROW_H + 12.0)))
	scroll.custom_minimum_size = Vector2(0, mini(infos.size(), fit) * (SLOT_ROW_H + 12.0) - 12.0 + 8.0)
	list.add_child(scroll)
	var box := VBoxContainer.new()
	box.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	box.add_theme_constant_override("separation", 12)
	scroll.add_child(_scroll_gutter(scroll, box))
	var nav: Array = [] # [slot button, delete button or null]
	var focus: Control = null
	for info: Dictionary in infos:
		var h := HBoxContainer.new()
		h.add_theme_constant_override("separation", 12)
		box.add_child(h)
		var b := _slot_button(info)
		b.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		b.pressed.connect(func(): on_pick.call(info))
		h.add_child(b)
		var del: Button = null
		if not bool(info["empty"]):
			del = _menu_button()
			del.text = "Delete"
			del.alignment = HORIZONTAL_ALIGNMENT_CENTER
			del.custom_minimum_size = Vector2(130, 0)
			del.mouse_entered.connect(del.grab_focus)
			var id: String = info["id"]
			var really := func():
				Saves.delete_slot(id)
				reopen.call()
			del.pressed.connect(func():
				_confirm("Delete this save?", "\"%s\"\nThis can't be undone." % info["name"], "Delete", false, really, reopen))
			h.add_child(del)
		else:
			var hole := Control.new()
			hole.custom_minimum_size = Vector2(130, 0)
			h.add_child(hole)
		nav.append([b, del])
		if info["id"] == focus_id:
			focus = b
	var close := _menu_button()
	_prompt(close, "Back  ({ui_cancel})")
	close.alignment = HORIZONTAL_ALIGNMENT_CENTER
	close.custom_minimum_size = Vector2(320, 0)
	close.size_flags_horizontal = Control.SIZE_SHRINK_CENTER
	close.mouse_entered.connect(close.grab_focus)
	close.pressed.connect(back)
	var gap := Control.new()
	gap.custom_minimum_size = Vector2(0, 6)
	list.add_child(gap)
	list.add_child(close)
	# Explicit focus: down the slots (never past the ones still scrolled out of view), across to Delete.
	for i in nav.size():
		var b: Button = nav[i][0]
		var del: Button = nav[i][1]
		var up: Button = nav[i - 1][0] if i > 0 else b
		var down: Button = nav[i + 1][0] if i + 1 < nav.size() else close
		b.focus_neighbor_top = b.get_path_to(up)
		b.focus_neighbor_bottom = b.get_path_to(down)
		b.focus_neighbor_left = b.get_path_to(b)
		b.focus_neighbor_right = b.get_path_to(del if del else b)
		if del:
			del.focus_neighbor_left = del.get_path_to(b)
			del.focus_neighbor_right = del.get_path_to(del)
			del.focus_neighbor_top = del.get_path_to(nav[i - 1][1] if i > 0 and nav[i - 1][1] else up)
			del.focus_neighbor_bottom = del.get_path_to(nav[i + 1][1] if i + 1 < nav.size() and nav[i + 1][1] else down)
	if not nav.is_empty():
		close.focus_neighbor_top = close.get_path_to(nav[nav.size() - 1][0])
		(focus if focus else nav[0][0] as Control).grab_focus()
	else:
		close.grab_focus()
	_menu_opened_frame = Engine.get_process_frames()


func _slot_button(info: Dictionary) -> Button:
	var b := _menu_button()
	# Laid out inside a 14 px margin (the button's own stylebox padding doesn't reach anchored
	# children); the text block (about 114 px) and the 16:9 thumbnail both fit with room to spare.
	b.custom_minimum_size = Vector2(0, SLOT_ROW_H)
	var pad := MarginContainer.new()
	pad.set_anchors_preset(Control.PRESET_FULL_RECT)
	for side: String in ["left", "top", "bottom"]:
		pad.add_theme_constant_override("margin_" + side, 14)
	pad.add_theme_constant_override("margin_right", 20)
	pad.mouse_filter = Control.MOUSE_FILTER_IGNORE
	b.add_child(pad)
	var h := HBoxContainer.new()
	h.add_theme_constant_override("separation", 22)
	h.mouse_filter = Control.MOUSE_FILTER_IGNORE
	pad.add_child(h)
	var frame := PanelContainer.new()
	var fb := StyleBoxFlat.new()
	fb.bg_color = Color(0.05, 0.05, 0.12)
	fb.set_corner_radius_all(10)
	frame.add_theme_stylebox_override("panel", fb)
	frame.custom_minimum_size = Vector2(192, 108)
	frame.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	frame.clip_children = CanvasItem.CLIP_CHILDREN_AND_DRAW # rounded corners on the thumbnail too
	frame.mouse_filter = Control.MOUSE_FILTER_IGNORE
	h.add_child(frame)
	var empty := bool(info["empty"])
	if not empty and info.get("thumb"):
		var t := TextureRect.new()
		t.texture = info["thumb"]
		t.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
		t.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_COVERED
		t.mouse_filter = Control.MOUSE_FILTER_IGNORE
		frame.add_child(t)
	else:
		var e := _icon(_candy_image() if empty else _moon_image(), 54)
		e.modulate.a = 0.35
		e.size_flags_horizontal = Control.SIZE_SHRINK_CENTER
		e.size_flags_vertical = Control.SIZE_SHRINK_CENTER
		e.mouse_filter = Control.MOUSE_FILTER_IGNORE
		frame.add_child(e)
	var v := VBoxContainer.new()
	v.alignment = BoxContainer.ALIGNMENT_CENTER
	v.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	v.add_theme_constant_override("separation", 2)
	v.mouse_filter = Control.MOUSE_FILTER_IGNORE
	h.add_child(v)
	var title := _display_label(25, CREAM if not empty else Color(0.7, 0.7, 0.85))
	title.text = "Empty slot" if empty else str(info["name"])
	title.text_overrun_behavior = TextServer.OVERRUN_TRIM_ELLIPSIS
	v.add_child(title)
	var when := _label(16, Color(0.8, 0.8, 1.0, 0.75))
	v.add_child(when)
	if empty:
		when.text = Saves.slot_label(str(info["id"]))
		return b
	var mode: int = clampi(int(info.get("mode", 1)), 0, 1)
	var line1 := _label(18, ORANGE if mode == 0 else Color(0.78, 0.65, 1.0))
	var area := str(info.get("area", ""))
	line1.text = Saves.MODE_NAMES[mode] + ("   ·   " + area if area != "" else "")
	v.add_child(line1)
	v.move_child(line1, 1)
	var bits := ["%s candy" % _thousands(int(info.get("candy", 0))), "%d houses" % int(info.get("houses", 0))]
	if mode == 1:
		bits.append("%d freed" % int(info.get("freed", 0)))
	var all_clear = info.get("complete", 0) # null in saves from before the house goals
	if all_clear != null and int(all_clear) > 0:
		bits.append("%d all clear" % int(all_clear))
	bits.append("%d/6 costumes" % int(info.get("costumes", 1)))
	bits.append(Saves.play_time_text(float(info.get("play_time", 0.0))) + " played")
	var line2 := _label(17, CREAM)
	line2.text_overrun_behavior = TextServer.OVERRUN_TRIM_ELLIPSIS
	line2.text = "   ·   ".join(bits)
	v.add_child(line2)
	v.move_child(line2, 2)
	when.text = "%s   ·   %s" % [Saves.slot_label(str(info["id"])), Saves.date_text(float(info.get("time", 0.0)))]
	if info.get("outdated", false):
		# A save from before the world rework: its places no longer exist (the game refuses it; overwriting is fine).
		when.text += "   ·   from an older version"
	return b


static func _thousands(n: int) -> String:
	var s := str(absi(n))
	var out := ""
	while s.length() > 3:
		out = "," + s.substr(s.length() - 3) + out
		s = s.substr(0, s.length() - 3)
	return ("-" if n < 0 else "") + s + out


## Wraps a ScrollContainer's content with a gutter on the right for its scrollbar (only while the
## scrollbar shows, so content that fits stays centred in the panel).
func _scroll_gutter(scroll: ScrollContainer, content: Control) -> MarginContainer:
	var m := MarginContainer.new()
	m.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	m.add_theme_constant_override("margin_left", 2)
	m.add_theme_constant_override("margin_right", 2)
	m.add_theme_constant_override("margin_top", 4)
	m.add_theme_constant_override("margin_bottom", 4)
	m.add_child(content)
	var bar := scroll.get_v_scroll_bar()
	bar.visibility_changed.connect(func(): m.add_theme_constant_override("margin_right", 20 if bar.visible else 2))
	return m


# ---------------------------------------------------------------- menus
func _open_menu(title: String, sub: String, border: Color) -> VBoxContainer:
	# Live photo mode releases the camera when gameplay opens a shop or travel menu.
	if _photo_mode:
		_photo_mode._exit_photo(false)
	_close_menu(false)
	_menu_kind = ""
	_preview_pivot = null
	# Dim the world (and any area banner) behind the panel so the menu reads cleanly.
	_menu_dim = ColorRect.new()
	_menu_dim.color = Color(0.02, 0.01, 0.07, 0.55)
	_menu_dim.set_anchors_preset(Control.PRESET_FULL_RECT)
	_root.add_child(_menu_dim)
	_menu = PanelContainer.new()
	var panel := _box(border, 26, Color(0.06, 0.06, 0.16, 0.98))
	panel.content_margin_left = 32
	panel.content_margin_right = 32
	panel.content_margin_top = 22
	panel.content_margin_bottom = 28
	panel.shadow_size = 18
	panel.shadow_color = Color(0, 0, 0, 0.45)
	_menu.add_theme_stylebox_override("panel", panel)
	_menu.anchor_left = 0.5
	_menu.anchor_right = 0.5
	_menu.anchor_top = 0.5
	_menu.anchor_bottom = 0.5
	# Fixed width, height fits the content (grows both ways from the centre).
	_menu.offset_left = -380
	_menu.offset_right = 380
	_menu.offset_top = 0
	_menu.offset_bottom = 0
	_menu.grow_horizontal = Control.GROW_DIRECTION_BOTH
	_menu.grow_vertical = Control.GROW_DIRECTION_BOTH
	_root.add_child(_menu)
	var v := VBoxContainer.new()
	v.add_theme_constant_override("separation", 10)
	_menu.add_child(v)
	var t := _display_label(40, border)
	t.text = title
	t.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	v.add_child(t)
	var s := _label(22, CREAM)
	s.text = sub
	s.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	s.visible = sub != ""
	v.add_child(s)
	var sep := HSeparator.new()
	sep.add_theme_constant_override("separation", 14)
	v.add_child(sep)
	return v


func _menu_button() -> Button:
	var b := Button.new()
	b.add_theme_font_size_override("font_size", 22)
	b.alignment = HORIZONTAL_ALIGNMENT_LEFT
	b.add_theme_stylebox_override("normal", _box(Color(0.4, 0.4, 0.7), 14, Color(0.12, 0.12, 0.26, 0.95)))
	b.add_theme_stylebox_override("hover", _box(ORANGE, 14, Color(0.2, 0.15, 0.3, 0.95)))
	b.add_theme_stylebox_override("focus", _box(ORANGE, 14, Color(0.25, 0.17, 0.32, 0.95)))
	b.add_theme_stylebox_override("pressed", _box(TEAL, 14, Color(0.15, 0.25, 0.3, 0.95)))
	b.add_theme_stylebox_override("disabled", _box(Color(0.3, 0.3, 0.4), 14, Color(0.1, 0.1, 0.16, 0.8)))
	b.add_theme_color_override("font_color", CREAM)
	b.add_theme_color_override("font_focus_color", Color(1.0, 0.95, 0.7))
	b.add_theme_color_override("font_hover_color", Color(1.0, 0.95, 0.7))
	b.add_theme_color_override("font_pressed_color", Color(1.0, 0.95, 0.7))
	b.add_theme_color_override("font_hover_pressed_color", Color(1.0, 0.95, 0.7))
	b.add_theme_color_override("font_disabled_color", Color(0.6, 0.6, 0.7))
	return b


func _finish_menu(list: VBoxContainer, focus: Button) -> Button:
	var close := _menu_button()
	_prompt(close, "Close  ({shop} / {ui_cancel})")
	close.alignment = HORIZONTAL_ALIGNMENT_CENTER
	close.custom_minimum_size = Vector2(320, 0)
	close.size_flags_horizontal = Control.SIZE_SHRINK_CENTER
	close.mouse_entered.connect(close.grab_focus)
	close.pressed.connect(func(): _close_menu(true))
	list.add_child(close)
	(focus if focus else close).grab_focus()
	_menu_opened_frame = Engine.get_process_frames()
	return close


func _close_menu(notify: bool) -> void:
	if _menu_dim:
		_menu_dim.queue_free()
		_menu_dim = null
	if _menu:
		_menu.queue_free()
		_menu = null
		if notify:
			menu_closed.emit()


func _process(delta: float) -> void:
	# (Defend Town Hall's turret view captures the mouse; any menu or the dev panel always gets the cursor back,
	# whether or not the game's own step runs under it.)
	if Input.mouse_mode == Input.MOUSE_MODE_CAPTURED and (_menu != null or _dev_open()):
		Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
	var typing := get_viewport().gui_get_focus_owner() is LineEdit
	if not _photo_mode and Input.is_action_just_pressed("toggle_hud") and not typing and not _defend_build:
		_root.visible = not _root.visible
	if Input.is_action_just_pressed("toggle_debug"):
		_debug.visible = not _debug.visible
	if _menu_kind == "options" and _menu:
		_options_input(delta)
	elif _menu and Engine.get_process_frames() != _menu_opened_frame:
		if _menu_kind == "sub":
			if (Input.is_action_just_pressed("ui_cancel") or Input.is_action_just_pressed("pause")) and _menu_back.is_valid():
				_menu_back.call()
		elif _menu_kind == "main" or _menu_kind == "results":
			pass # the title screen only closes by picking a mode; Defend Town Hall's results by a choice
		elif Input.is_action_just_pressed("shop") or Input.is_action_just_pressed("ui_cancel") or (_menu_kind == "pause" and Input.is_action_just_pressed("pause")):
			_close_menu(true)
		elif _menu_kind == "shop" and Input.is_action_just_pressed("shop_tab_prev"):
			shop_tab.emit(-1)
		elif _menu_kind == "shop" and Input.is_action_just_pressed("shop_tab_next"):
			shop_tab.emit(1)
	if _preview_pivot and is_instance_valid(_preview_pivot):
		_preview_pivot.rotate_y(delta * 0.8)
	_update_arrow(delta)
	if _toast_t > 0.0:
		_toast_t -= delta
		_toast_panel.modulate.a = clampf(_toast_t / 0.6, 0.0, 1.0)
	if _hint_t > 0.0:
		_hint_t -= delta
		_hint.modulate.a = clampf(_hint_t / 1.5, 0.0, 1.0)


## The Options screen: back, tab switching, and left / right (held: repeating) on the focused row.
func _options_input(delta: float) -> void:
	if not _capture.is_empty():
		_capture["t"] = float(_capture["t"]) - delta
		if _capture["kind"] == "pad" and float(_capture["t"]) <= 0.0:
			_end_capture()
		return
	var frame := Engine.get_process_frames()
	if frame == _menu_opened_frame or frame == _capture_end_frame:
		return
	if Input.is_action_just_pressed("ui_cancel") or Input.is_action_just_pressed("pause"):
		_options_back()
		return
	if Input.is_action_just_pressed("shop_tab_prev") or Input.is_action_just_pressed("shop_tab_next"):
		_options_tab = posmod(_options_tab + (-1 if Input.is_action_just_pressed("shop_tab_prev") else 1), OPTION_TABS.size())
		_build_options()
		return
	var f := get_viewport().gui_get_focus_owner()
	if f == null or not f.has_meta("step"):
		_hold_dir = 0
		return
	var step: Callable = f.get_meta("step")
	if Input.is_action_just_pressed("ui_accept"):
		step.call(1)
	var dir := 0
	if Input.is_action_pressed("ui_left"):
		dir = -1
	elif Input.is_action_pressed("ui_right"):
		dir = 1
	if dir == 0:
		_hold_dir = 0
	elif dir != _hold_dir:
		_hold_dir = dir
		_hold_t = 0.4
		step.call(dir)
	else:
		_hold_t -= delta
		if _hold_t <= 0.0:
			_hold_t = 0.08 if f.has_meta("slider") else 0.25
			step.call(dir)


# ---------------------------------------------------------------- Defend Town Hall: the dev menu and the crosshair
## Ctrl+Alt+D (docs/design/defend-town-hall.md, section 14, item 15): a small panel over the play screen (the night
## keeps going) with the enemy count and health multipliers. The game keeps the values for the session
## (FestivalGame.defend_dev_get / defend_dev_set); nothing is saved.
const DEV_COUNT := [0.25, 0.5, 1.0, 1.5, 2.0, 3.0, 4.0, 5.0, 6.0, 8.0, 10.0]
const DEV_HP := [0.1, 0.25, 0.5, 0.75, 1.0, 1.5, 2.0, 3.0, 5.0, 10.0, 25.0]
## The spawns-to-health ratio (section 14, item 17): 0 off, 1 half the health brings twice the bodies.
const DEV_RATIO := [0.0, 0.25, 0.5, 0.75, 1.0, 1.25, 1.5, 2.0, 3.0]
var _dev_panel: PanelContainer
var _dev_values := {} # key -> the Label showing it
var _dev_note: Label


func _dev_game() -> Node:
	var g := get_tree().current_scene
	return g if g and g.has_method("defend_dev_get") else null


func _toggle_dev() -> void:
	var g := _dev_game()
	if g == null:
		return
	if _dev_panel == null:
		_build_dev()
	_dev_panel.visible = not _dev_panel.visible
	if not _dev_panel.visible and _wave_panel != null:
		_wave_panel.visible = false # (the chord closes the wave editor with the panel)
	g.defend_dev_set("panel", _dev_open())
	_dev_refresh()


## The dev panel or the wave editor is up (the game lets the mouse go meanwhile).
func _dev_open() -> bool:
	return (_dev_panel != null and _dev_panel.visible) or (_wave_panel != null and _wave_panel.visible)


func _build_dev() -> void:
	_dev_panel = PanelContainer.new()
	_dev_panel.add_theme_stylebox_override("panel", _box(Color(0.55, 1.0, 0.6), 16))
	_dev_panel.anchor_left = 0.0
	_dev_panel.anchor_top = 0.5
	_dev_panel.anchor_bottom = 0.5
	_dev_panel.offset_left = 28
	_dev_panel.offset_top = -150
	_dev_panel.mouse_filter = Control.MOUSE_FILTER_STOP
	_root.add_child(_dev_panel)
	var col := VBoxContainer.new()
	col.add_theme_constant_override("separation", 8)
	_dev_panel.add_child(col)
	var title := _display_label(26, Color(0.6, 1.0, 0.65))
	title.text = "Dev  (Ctrl+Alt+D)"
	col.add_child(title)
	for row in [["count", "Enemy count", DEV_COUNT], ["hp", "Enemy health", DEV_HP], ["boss_hp", "Boss health", DEV_HP], ["ratio", "Spawns per health", DEV_RATIO]]:
		var key: String = row[0]
		var steps: Array = row[2]
		var h := HBoxContainer.new()
		h.add_theme_constant_override("separation", 10)
		col.add_child(h)
		var lab := _label(20, CREAM)
		lab.text = row[1]
		lab.custom_minimum_size = Vector2(170, 0)
		h.add_child(lab)
		var minus := _dev_button("-")
		minus.pressed.connect(func(): _dev_step(key, steps, -1))
		h.add_child(minus)
		var v := _display_label(24, DEFEND_GOLD)
		v.custom_minimum_size = Vector2(90, 0)
		v.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
		h.add_child(v)
		_dev_values[key] = v
		var plus := _dev_button("+")
		plus.pressed.connect(func(): _dev_step(key, steps, 1))
		h.add_child(plus)
	var reset := _dev_button("Reset all")
	reset.pressed.connect(func():
		var g := _dev_game()
		if g:
			var d: Dictionary = g.defend_dev_get()
			for k in ["count", "hp", "boss_hp", "ratio"]:
				g.defend_dev_set(k, float(d.get(k + "_default", 1.0)))
		_dev_refresh())
	col.add_child(reset)
	var waves := _dev_button("Wave editor...")
	waves.name = "WaveEditorButton"
	waves.pressed.connect(_toggle_waves)
	col.add_child(waves)
	_dev_note = _label(15, Color(0.85, 0.9, 1.0, 0.85))
	_dev_note.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_dev_note.custom_minimum_size = Vector2(400, 0)
	col.add_child(_dev_note)
	_dev_panel.visible = false


func _dev_button(text: String) -> Button:
	var b := Button.new()
	b.text = text
	b.focus_mode = Control.FOCUS_NONE # (never takes the keyboard: Space still jumps, Enter does nothing here)
	b.add_theme_font_size_override("font_size", 20)
	b.custom_minimum_size = Vector2(44, 36)
	return b


func _dev_step(key: String, steps: Array, dir: int) -> void:
	var g := _dev_game()
	if g == null:
		return
	var now := float(g.defend_dev_get().get(key, 1.0))
	var i := 0
	for k in steps.size():
		if absf(float(steps[k]) - now) < absf(float(steps[i]) - now):
			i = k
	g.defend_dev_set(key, float(steps[clampi(i + dir, 0, steps.size() - 1)]))
	_dev_refresh()


func _dev_refresh() -> void:
	var g := _dev_game()
	if g == null or _dev_panel == null:
		return
	var d: Dictionary = g.defend_dev_get()
	for k in _dev_values:
		var val := str(snappedf(float(d.get(k, 1.0)), 0.01))
		(_dev_values[k] as Label).text = (("off" if float(d.get(k, 1.0)) <= 0.0 else val) if k == "ratio" else "x%s" % val)
	var where := "" if bool(d.get("defend", false)) else "\nOnly Defend Town Hall reads these."
	_dev_note.text = "Count: from the next group spawned (alive cap %d). Health: monsters spawned from now on. Spawns per health: weaker kinds (and lower health) come in bigger packs; 1 = half the health, twice as many.%s" % [int(d.get("cap", 40)), where]


## The wave editor (section 14, item 20), opened from the dev panel: each wave's boss and so many of each kind and
## tier. A wave nobody wrote shows the director's plan for this night; changing anything writes it. Every change is
## saved at once by the game (FestivalGame.defend_waves_get / defend_waves_set / defend_waves_reset).
var _wave_panel: PanelContainer
var _wave_n := 1
var _wave_title: Label
var _wave_state: Label
var _wave_info: Label
var _wave_boss: OptionButton
var _wave_rows: VBoxContainer
var _wave_data := {}


func _toggle_waves() -> void:
	var g := _dev_game()
	if g == null:
		return
	if _wave_panel == null:
		_build_waves()
	_wave_panel.visible = not _wave_panel.visible
	if _wave_panel.visible:
		var cur := int(g.defend_waves_get(1).get("current", 0))
		_wave_n = cur if cur > 0 else _wave_n
		_wave_rebuild()
	g.defend_dev_set("panel", _dev_open())


func _build_waves() -> void:
	_wave_panel = PanelContainer.new()
	_wave_panel.name = "WaveEditor"
	_wave_panel.add_theme_stylebox_override("panel", _box(Color(0.55, 1.0, 0.6), 16))
	_wave_panel.anchor_left = 1.0
	_wave_panel.anchor_right = 1.0
	_wave_panel.anchor_top = 0.5
	_wave_panel.anchor_bottom = 0.5
	_wave_panel.offset_left = -700
	_wave_panel.offset_right = -28
	_wave_panel.offset_top = -330
	_wave_panel.offset_bottom = 330
	_wave_panel.mouse_filter = Control.MOUSE_FILTER_STOP
	_root.add_child(_wave_panel)
	var col := VBoxContainer.new()
	col.add_theme_constant_override("separation", 8)
	_wave_panel.add_child(col)
	var top := HBoxContainer.new()
	top.add_theme_constant_override("separation", 10)
	col.add_child(top)
	var prev := _dev_button("<")
	prev.name = "WavePrev"
	prev.pressed.connect(func(): _wave_go(-1))
	top.add_child(prev)
	_wave_title = _display_label(28, Color(0.6, 1.0, 0.65))
	_wave_title.custom_minimum_size = Vector2(230, 0)
	_wave_title.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	top.add_child(_wave_title)
	var next := _dev_button(">")
	next.name = "WaveNext"
	next.pressed.connect(func(): _wave_go(1))
	top.add_child(next)
	var close := _dev_button("Close")
	close.pressed.connect(_toggle_waves)
	top.add_child(close)
	_wave_state = _label(17, Color(0.85, 0.9, 1.0, 0.9))
	_wave_state.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	col.add_child(_wave_state)
	var bh := HBoxContainer.new()
	bh.add_theme_constant_override("separation", 10)
	col.add_child(bh)
	var bl := _label(20, CREAM)
	bl.text = "Boss"
	bl.custom_minimum_size = Vector2(70, 0)
	bh.add_child(bl)
	_wave_boss = OptionButton.new()
	_wave_boss.name = "WaveBoss"
	_wave_boss.focus_mode = Control.FOCUS_NONE
	_wave_boss.add_theme_font_size_override("font_size", 18)
	_wave_boss.item_selected.connect(func(_i): _wave_commit(false))
	bh.add_child(_wave_boss)
	var head := _label(16, Color(0.85, 0.9, 1.0, 0.7))
	head.text = "Enemy                                    Size              How many"
	col.add_child(head)
	var scroll := ScrollContainer.new()
	scroll.custom_minimum_size = Vector2(640, 330)
	scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
	col.add_child(scroll)
	_wave_rows = VBoxContainer.new()
	_wave_rows.name = "WaveRows"
	_wave_rows.add_theme_constant_override("separation", 6)
	_wave_rows.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	scroll.add_child(_wave_rows)
	var bottom := HBoxContainer.new()
	bottom.add_theme_constant_override("separation", 10)
	col.add_child(bottom)
	var add := _dev_button("+ Add enemy")
	add.name = "WaveAdd"
	add.pressed.connect(func():
		_wave_add_row(0, 0, 4)
		_wave_commit(false))
	bottom.add_child(add)
	var revert := _dev_button("Back to the director's plan")
	revert.name = "WaveRevert"
	revert.pressed.connect(func():
		var g := _dev_game()
		if g:
			g.defend_waves_reset(_wave_n)
		_wave_rebuild())
	bottom.add_child(revert)
	_wave_info = _label(15, Color(0.85, 0.9, 1.0, 0.85))
	_wave_info.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_wave_info.custom_minimum_size = Vector2(640, 0)
	col.add_child(_wave_info)
	_wave_panel.visible = false


func _wave_go(dir: int) -> void:
	_wave_n = clampi(_wave_n + dir, 1, int(_wave_data.get("max_wave", 30)))
	_wave_rebuild()


## The whole editor from the game's data for the wave (the rows too).
func _wave_rebuild() -> void:
	var g := _dev_game()
	if g == null or _wave_panel == null:
		return
	_wave_data = g.defend_waves_get(_wave_n)
	_wave_boss.clear()
	for b in _wave_data.get("bosses", []):
		_wave_boss.add_item(str(b))
	_wave_boss.select(int(_wave_data.get("boss", 0)))
	for c in _wave_rows.get_children():
		_wave_rows.remove_child(c)
		c.queue_free()
	for e in _wave_data.get("entries", []):
		_wave_add_row(int(e.get("type", 0)), int(e.get("tier", 0)), int(e.get("count", 0)))
	_wave_refresh()


func _wave_add_row(type: int, tier: int, count: int) -> void:
	var h := HBoxContainer.new()
	h.add_theme_constant_override("separation", 10)
	_wave_rows.add_child(h)
	var kind := OptionButton.new()
	kind.name = "Kind"
	kind.focus_mode = Control.FOCUS_NONE
	kind.add_theme_font_size_override("font_size", 18)
	kind.custom_minimum_size = Vector2(260, 0)
	for t in _wave_data.get("types", []):
		kind.add_item(str(t))
	kind.select(type)
	kind.item_selected.connect(func(_i): _wave_commit(false))
	h.add_child(kind)
	var tier_opt := OptionButton.new()
	tier_opt.name = "Tier"
	tier_opt.focus_mode = Control.FOCUS_NONE
	tier_opt.add_theme_font_size_override("font_size", 18)
	tier_opt.custom_minimum_size = Vector2(120, 0)
	for t in _wave_data.get("tiers", []):
		tier_opt.add_item(str(t))
	tier_opt.select(tier)
	tier_opt.item_selected.connect(func(_i): _wave_commit(false))
	h.add_child(tier_opt)
	var n := SpinBox.new()
	n.name = "Count"
	n.min_value = 0
	n.max_value = int(_wave_data.get("max_count", 200))
	n.step = 1
	n.value = count
	n.custom_minimum_size = Vector2(120, 0)
	n.value_changed.connect(func(_v): _wave_commit(false))
	h.add_child(n)
	var x := _dev_button("x")
	x.name = "Remove"
	x.pressed.connect(func():
		_wave_rows.remove_child(h)
		h.queue_free()
		_wave_commit(false))
	h.add_child(x)


## The rows as the game wants them, sent at once (the game saves and, for the coming wave, redraws its preview).
func _wave_commit(rebuild: bool) -> void:
	var g := _dev_game()
	if g == null:
		return
	var entries := []
	for h in _wave_rows.get_children():
		if h.is_queued_for_deletion():
			continue
		var kind := h.get_node("Kind") as OptionButton
		var tier_opt := h.get_node("Tier") as OptionButton
		var n := h.get_node("Count") as SpinBox
		entries.append({"type": kind.selected, "tier": tier_opt.selected, "count": int(n.value)})
	g.defend_waves_set(_wave_n, {"boss": _wave_boss.selected, "entries": entries})
	if rebuild:
		_wave_rebuild()
	else:
		_wave_data = g.defend_waves_get(_wave_n)
		_wave_refresh()


func _wave_refresh() -> void:
	var d := _wave_data
	var endless := _wave_n > int(d.get("night_waves", 15))
	_wave_title.text = "Wave %d%s" % [_wave_n, " (Endless)" if endless else ""]
	var here := " This is the coming wave." if int(d.get("current", 0)) == _wave_n else ""
	if bool(d.get("custom", false)):
		_wave_state.text = "Written by you: this wave comes like this on every night." + here
	else:
		_wave_state.text = "The director's plan for this night. Change anything to write your own." + here
	var extras := ""
	if bool(d.get("rush", false)):
		extras += " Rush: groups come twice as fast for the first 30 s."
	if bool(d.get("double", false)):
		extras += " Double groups: two at once, down two lanes."
	_wave_info.text = "%d bodies, budget %d (the director's: %d bodies, budget %d), most alive at once about %d.%s\n%s\nCounts are for Spooky (Cozy x0.75, Nightmare x1.3). The dev menu's count multiplier still applies; the spawns-per-health ratio does not. Saved to %s." % [
		int(d.get("bodies", 0)), int(d.get("budget", 0)), int(d.get("generated_bodies", 0)), int(d.get("generated_budget", 0)), int(d.get("peak", 0)), extras,
		"Next: " + str(d.get("summary", "")), str(d.get("path", ""))]


## Defend Town Hall's turret view (section 14, item 16): the crosshair in the middle of the screen. state: 0 plain,
## 1 on a monster the turret can hit (red), 2 the point out of its reach (dim).
class Crosshair extends Control:
	var state := 0

	func _draw() -> void:
		var c := size * 0.5
		var col := Color(1.0, 0.96, 0.88)
		if state == 1:
			col = Color(1.0, 0.36, 0.3)
		elif state == 2:
			col = Color(0.75, 0.75, 0.85, 0.45)
		var ink := Color(0.08, 0.03, 0.12, 0.8 if state != 2 else 0.35)
		var gap := 7.0 if state != 1 else 5.0
		var arm := 11.0
		for d in [Vector2(1, 0), Vector2(-1, 0), Vector2(0, 1), Vector2(0, -1)]:
			draw_line(c + d * gap, c + d * (gap + arm), ink, 5.0)
		for d in [Vector2(1, 0), Vector2(-1, 0), Vector2(0, 1), Vector2(0, -1)]:
			draw_line(c + d * gap, c + d * (gap + arm), col, 2.5)
		draw_circle(c, 3.2, ink)
		draw_circle(c, 2.0, col)


var _crosshair: Crosshair


func defend_crosshair(on: bool, state: int) -> void:
	if _crosshair == null:
		_crosshair = Crosshair.new()
		_crosshair.mouse_filter = Control.MOUSE_FILTER_IGNORE
		_crosshair.anchor_left = 0.5
		_crosshair.anchor_right = 0.5
		_crosshair.anchor_top = 0.5
		_crosshair.anchor_bottom = 0.5
		_crosshair.offset_left = -24
		_crosshair.offset_right = 24
		_crosshair.offset_top = -24
		_crosshair.offset_bottom = 24
		_root.add_child(_crosshair)
	_crosshair.visible = on
	_crosshair.state = state
	_crosshair.queue_redraw()