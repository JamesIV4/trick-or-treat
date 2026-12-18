extends Control
## Each contact keeps its role until release, even when crossing the screen.
const MOVE := ["move_left", "move_right", "move_forward", "move_back"]
const GOLD := Color("#ffbd65")
const MINT := Color("#78f5db")
const LILAC := Color("#c8abff")
const INK := Color("#211635")
var enabled := DisplayServer.is_touchscreen_available() or OS.has_feature("mobile")
var active := false
var buttons := {}
var fingers := {}
var origin := Vector2.ZERO
var look_position := Vector2.ZERO
var stick := Vector2.ZERO
var radius := 128.0
var camera: Node
var _mouse_emulation := Input.emulate_mouse_from_touch


func _ready() -> void:
	mouse_filter = MOUSE_FILTER_IGNORE
	set_anchors_and_offsets_preset(PRESET_FULL_RECT)
	resized.connect(_layout)
	_layout()
	hide()


func _layout() -> void:
	_clear()
	var unit := minf(size.x, size.y) / 1080.0
	if size.y > size.x:
		unit *= 1.38
	radius = 128.0 * unit
	var corner := size - Vector2(62, 68) * unit
	buttons.clear()
	# Thumb arc, with the two most frequently held actions largest.
	for item in [
		["jump", 113, 108, 94, MINT], ["attack", 94, 306, 83, GOLD],
		["spin", 279, 225, 77, LILAC], ["roll", 302, 60, 69, GOLD],
		["drop", 244, 389, 64, MINT],
	]:
		buttons[item[0]] = [corner - Vector2(item[1], item[2]) * unit, item[3] * unit, item[4]]
	var top := 280.0 if size.y > size.x else 98.0
	var x := 110.0 if size.y > size.x else 360.0
	for action in ["pause", "shop", "summon_car", "next_costume"]:
		buttons[action] = [Vector2(x, top) * unit, 62.0 * unit, GOLD]
		x += 147.0
	queue_redraw()


func set_playing(playing: bool) -> void:
	if active != playing:
		active = playing
		_clear()
		# Mouse clicks cast fire. Only menus should turn finger taps into clicks.
		Input.emulate_mouse_from_touch = false if active else _mouse_emulation
	visible = active and enabled


func _exit_tree() -> void:
	_clear()
	Input.emulate_mouse_from_touch = _mouse_emulation


func _notification(what: int) -> void:
	if what == NOTIFICATION_APPLICATION_FOCUS_OUT or what == NOTIFICATION_APPLICATION_PAUSED:
		_clear()


func _clear() -> void:
	for id in fingers.keys():
		_release(id)


func _release(id: int) -> void:
	var role: String = fingers.get(id, "")
	fingers.erase(id)
	match role:
		"move":
			_move(Vector2.ZERO)
		"look":
			if is_instance_valid(camera):
				camera.touch_look(Vector2.ZERO, false)
		"":
			return
		_:
			Input.action_release(role)
	queue_redraw()


func _move(offset: Vector2) -> void:
	stick = (offset / radius).limit_length()
	var strengths := [-stick.x, stick.x, -stick.y, stick.y]
	for i in MOVE.size():
		if strengths[i] > 0.0:
			Input.action_press(MOVE[i], strengths[i])
		else:
			Input.action_release(MOVE[i])
	queue_redraw()


func _input(event: InputEvent) -> void:
	if event is InputEventScreenTouch:
		enabled = true
		if not active:
			return
		show()
		_release(event.index)
		if event.pressed and not event.canceled:
			var p: Vector2 = event.position
			var role := "move" if p.x < size.x * 0.5 else "look"
			for action: String in buttons:
				var b: Array = buttons[action]
				if p.distance_to(b[0]) <= b[1] + 6.0:
					role = action
					break
			if not fingers.values().has(role):
				fingers[event.index] = role
				match role:
					"move":
						origin = p
					"look":
						look_position = p
						camera.touch_look(Vector2.ZERO, true)
					_:
						Input.action_press(role)
				queue_redraw()
	elif event is InputEventScreenDrag and active:
		match fingers.get(event.index, ""):
			"move":
				_move(event.position - origin)
			"look":
				# Browser drag deltas can include the distance to a newly added
				# finger. Only this contact's absolute positions define the swipe.
				var motion: Vector2 = event.position - look_position
				look_position = event.position
				var gain := float(Settings.get_value("controls", "touch_sensitivity"))
				camera.touch_look(motion * (3.0 * gain / minf(size.x, size.y)), true)
	else:
		return
	get_viewport().set_input_as_handled()


func _draw() -> void:
	var held := fingers.values()
	if held.has("move"):
		draw_circle(origin, radius, Color(INK, 0.4), true, -1, true)
		draw_circle(origin, radius, Color(MINT, 0.7), false, 5, true)
		draw_circle(origin + stick * radius, radius * 0.43, Color(MINT, 0.83), true, -1, true)
	for action: String in buttons:
		var b: Array = buttons[action]
		var r: float = b[1]
		var accent: Color = b[2]
		var down := held.has(action)
		draw_set_transform(b[0], 0, Vector2.ONE * r / 64.0)
		if down:
			draw_circle(Vector2.ZERO, 73, Color(accent, 0.3), true, -1, true)
		draw_circle(Vector2.ZERO, 62, accent if down else Color(INK, 0.57), true, -1, true)
		draw_circle(Vector2.ZERO, 62, Color.WHITE if down else Color(accent, 0.87), false, 4, true)
		_icon(action, INK if down else Color("#fff3d9"))
	draw_set_transform(Vector2.ZERO)


func _icon(action: String, c: Color) -> void:
	match action:
		"pause":
			for x in [-13, 13]:
				draw_line(Vector2(x, -23), Vector2(x, 23), c, 11, true)
		"shop":
			draw_polyline([Vector2(-24,-11), Vector2(24,-11), Vector2(27,24), Vector2(-27,24), Vector2(-24,-11)], c, 6, true)
			draw_arc(Vector2(0,-10), 13, PI, TAU, 20, c, 6, true)
		"summon_car":
			draw_polyline([Vector2(-29,14),Vector2(-29,-4),Vector2(-19,-21),Vector2(19,-21),Vector2(29,-4),Vector2(29,14),Vector2(-29,14)], c, 6, true)
			draw_line(Vector2(-28,-4), Vector2(28,-4), c, 5, true)
			for x in [-19,19]:
				draw_circle(Vector2(x,20), 7, c)
		"next_costume":
			draw_polyline([Vector2(-14,-26), Vector2(0,-14), Vector2(14,-26), Vector2(34,-10), Vector2(24,3), Vector2(17,-1), Vector2(17,27), Vector2(-17,27), Vector2(-17,-1), Vector2(-24,3), Vector2(-34,-10), Vector2(-14,-26)], c, 6, true)
		"jump", "drop":
			var d := 1 if action == "jump" else -1
			draw_polyline([Vector2(-26,2*d),Vector2(0,-26*d),Vector2(26,2*d)], c, 8, true)
			draw_line(Vector2(0,-23*d), Vector2(0,25*d), c, 8, true)
			draw_line(Vector2(-19,32*d), Vector2(19,32*d), c, 5, true)
		"attack":
			draw_colored_polygon([Vector2(-3,-36),Vector2(17,-12),Vector2(21,-19),Vector2(27,5),Vector2(20,22),Vector2(0,31),Vector2(-20,23),Vector2(-27,7),Vector2(-19,-13),Vector2(-13,-3),Vector2(-4,-18)], c)
			draw_colored_polygon([Vector2(1,-6),Vector2(12,13),Vector2(0,27),Vector2(-11,14)], INK)
		"spin":
			var path := PackedVector2Array()
			for i in 64:
				path.append(Vector2.from_angle(i * 0.17) * (3 + i * 0.49))
			draw_polyline(path, c, 6, true)
		"roll":
			draw_arc(Vector2.ZERO, 26, -0.5, 4.6, 40, c, 7, true)
			draw_polyline([Vector2(-13,-37),Vector2(2,-26),Vector2(-11,-12)], c, 7, true)
