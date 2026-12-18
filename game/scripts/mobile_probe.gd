extends CanvasLayer
## On-device scene probe, for finding what a slow spot costs on the phone that is slow there. Only
## made when asked for: add ?probe=1 to the game's address in a browser, or run with --mobile-probe.
##
## The line at the top says what the frame holds: frame rate, the slowest frame of the last second,
## 3D scale, draw calls, triangles and how many monsters are awake. If the frame rate falls while the
## counts stay put and the slowest frame is short, the device slowed down (heat); if the counts rose,
## the scene got heavier; if the slowest frame is long, the game is stalling (something being made).
##
## "Run probe" hides one layer of the scene at a time for a few seconds and lists the frame rate
## without it, on this device: stand still at the slow spot and press it. It also tries the 3D at a
## quarter scale (does the frame rate follow the pixels?) and with no 3D at all (what the game's own
## work leaves), with the monsters frozen but drawn, and with the game paused (the picture without the
## game's own thinking), and the 3D at full scale (what the scaled-down 3D saves, less what scaling it
## back up costs). In a browser each row also splits the time from one frame to the next three ways
## (tools/web_page_probe.js): the game's and engine's own code; the wait on the browser's GPU process
## while it works through the frame's drawing commands; and the rest, when no frame is being made. At
## the display's rate the rest is spare time. Below it, long code means the game's own work is the
## limit, a long wait that the number of drawing commands is, and a long rest with both others short
## that the graphics chip is still busy with the pixels. Each row is the median frame over a few seconds, so a one-off stall when a
## layer goes or comes back does not count. The first and last rows are the untouched scene: if they
## differ, the device's speed changed during the run and the rows between are only a rough guide.

const HOLD := 2.5 # seconds measured per row
const SETTLE := 0.6 # seconds let pass after a change before measuring

var results := "" # the last run's table (tools/test_mobile_probe.gd reads it)

var _stats: Label
var _button: Button
var _panel: PanelContainer
var _table: Label
var _busy := false
var _t := 0.0
var _last_usec := 0
var _slow := 0.0 # the longest frame of the second being counted, in ms
var _slow_shown := 0.0
var _slow_t := 0.0
var _web_timing := false # the page times frames for us (tools/web_page_probe.js)


func _ready() -> void:
	layer = 101
	process_mode = Node.PROCESS_MODE_ALWAYS
	var column := VBoxContainer.new()
	column.set_anchors_preset(Control.PRESET_TOP_WIDE)
	column.offset_top = 6
	column.mouse_filter = Control.MOUSE_FILTER_IGNORE
	column.add_theme_constant_override("separation", 6)
	add_child(column)
	_stats = Label.new()
	_stats.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	_stats.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_stats.custom_minimum_size = Vector2(0, 156) # the button sits under the HUD's own row of buttons
	_style(_stats, 28)
	column.add_child(_stats)
	_button = Button.new()
	_button.text = "Run probe"
	_button.focus_mode = Control.FOCUS_NONE
	_button.custom_minimum_size = Vector2(260, 84)
	_button.size_flags_horizontal = Control.SIZE_SHRINK_CENTER
	_button.add_theme_font_size_override("font_size", 30)
	_button.pressed.connect(run)
	column.add_child(_button)
	_panel = PanelContainer.new()
	_panel.set_anchors_preset(Control.PRESET_CENTER)
	_panel.grow_horizontal = Control.GROW_DIRECTION_BOTH
	_panel.grow_vertical = Control.GROW_DIRECTION_BOTH
	_panel.visible = false
	var back := StyleBoxFlat.new()
	back.bg_color = Color(0.03, 0.03, 0.08, 0.9)
	back.set_content_margin_all(18)
	back.set_corner_radius_all(10)
	_panel.add_theme_stylebox_override("panel", back)
	_panel.gui_input.connect(func(ev: InputEvent) -> void:
		if ev is InputEventMouseButton and ev.pressed:
			_panel.visible = false)
	add_child(_panel)
	_table = Label.new()
	_table.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_style(_table, 26)
	_panel.add_child(_table)
	# During play the touch controls take every touch first and finger taps make no mouse clicks
	# (scripts/touch_controls.gd), so the probe reads touches itself, and from the end of the tree:
	# input goes to the last node first.
	get_tree().scene_changed.connect(_to_front)
	_to_front()
	_web_timing = OS.has_feature("web") and bool(JavaScriptBridge.eval("!!window.totProbe", true))


## The page's medians since the last call: [code ms (the wait included), of which waiting on the GPU
## process ms, ms from one frame to the next], or [].
func _take_web_timing() -> Array:
	if not _web_timing:
		return []
	var parts := str(JavaScriptBridge.eval("window.totProbe.take()", true)).split(",")
	return [parts[0].to_float(), parts[1].to_float(), parts[3].to_float()] if parts.size() == 4 and parts[2].to_int() > 0 else []


func _to_front() -> void:
	get_parent().move_child(self, -1)


func _input(event: InputEvent) -> void:
	if not (event is InputEventScreenTouch) or not event.pressed:
		return
	if _panel.visible:
		_panel.visible = false
	elif not _busy and _button.get_global_rect().has_point(event.position):
		run()
	else:
		return
	get_viewport().set_input_as_handled()


func _style(label: Label, size: int) -> void:
	label.add_theme_font_size_override("font_size", size)
	label.add_theme_color_override("font_color", Color(0.85, 1.0, 0.85))
	label.add_theme_color_override("font_outline_color", Color(0, 0, 0, 0.85))
	label.add_theme_constant_override("outline_size", 5)


func _process(delta: float) -> void:
	# The slowest frame of each second, on the wall clock: a low frame rate with a short slowest frame
	# is a steady load; with a long one it is a few stalls.
	var now := Time.get_ticks_usec()
	if _last_usec > 0:
		_slow = maxf(_slow, (now - _last_usec) / 1000.0)
	_last_usec = now
	_slow_t += delta
	if _slow_t >= 1.0:
		_slow_shown = _slow
		_slow = 0.0
		_slow_t = 0.0
	_t -= delta
	if _t > 0.0 or _busy:
		return
	_t = 0.25
	var awake := 0
	var monsters := get_tree().get_nodes_in_group("mobile_monsters")
	for m in monsters:
		awake += int(m.is_physics_processing())
	var split := _take_web_timing()
	var timing := "" if split.is_empty() else "  ·  code %.1f + GPU wait %.1f + rest %.1f ms" % [split[0] - split[1], split[1], maxf(split[2] - split[0], 0.0)]
	_stats.text = "%d fps, slowest frame %d ms%s  ·  %d%%  ·  %d draws  ·  %dk tris  ·  %d of %d monsters awake" % [
		Engine.get_frames_per_second(), roundi(_slow_shown), timing, roundi(get_tree().root.scaling_3d_scale * 100.0),
		Performance.get_monitor(Performance.RENDER_TOTAL_DRAW_CALLS_IN_FRAME),
		roundi(Performance.get_monitor(Performance.RENDER_TOTAL_PRIMITIVES_IN_FRAME) / 1000.0), awake, monsters.size()]


## The scene's layers: [name, nodes]. Found by what the nodes are, when the probe runs.
func _layers(scene: Node) -> Array:
	var found := {}
	var order := ["trees, yard props and doors", "candy", "houses", "street", "grass, strings and leaves", "lights",
		"monsters and nests", "hills and forest", "sky", "player", "screen effects", "HUD"]
	for name in order:
		found[name] = []
	for hood in scene.find_children("*", "NeighborhoodGenerator", true, false):
		var world := hood.get_node_or_null("World")
		if world == null:
			continue
		for c in world.get_children():
			var n := str(c.name)
			if not (c is Node3D) or c is Light3D or c is CollisionObject3D:
				continue
			if c.get_class() == "CandyField":
				found["candy"].append(c)
			elif c is MeshInstance3D and (n.begins_with("Lot") or n.begins_with("Awning")):
				found["houses"].append(c)
			elif c is MeshInstance3D and (n == "Street" or n == "Boundary" or n == "Ground"):
				found["street"].append(c)
			elif c is MultiMeshInstance3D:
				found["grass, strings and leaves"].append(c)
			elif c.find_children("*", "VisualInstance3D", true, false).size() > c.find_children("*", "Light3D", true, false).size() or c is VisualInstance3D:
				found["trees, yard props and doors"].append(c)
	found["lights"] = scene.find_children("*", "OmniLight3D", true, false)
	found["monsters and nests"] = scene.find_children("* Infestation", "Node3D", true, false)
	if scene.has_node("WildMonsters"):
		found["monsters and nests"].append(scene.get_node("WildMonsters"))
	# The open world's chunks: what the streamer holds besides the neighbourhoods and their infestations.
	var streamer := scene.get_node_or_null("World")
	if streamer:
		for c in streamer.get_children():
			if c.get_class() == "Node3D" and not str(c.name).ends_with(" Infestation"):
				found["hills and forest"].append(c)
	for pair in [["sky", "StormSky"], ["player", "Player"], ["HUD", "HUD"]]:
		if scene.has_node(pair[1]):
			found[pair[0]].append(scene.get_node(pair[1]))
	if scene.has_node("PostFX"):
		found["screen effects"] = scene.get_node("PostFX").find_children("*", "CanvasLayer", true, false)
	var out := []
	for name in order:
		if not found[name].is_empty():
			out.append([name, found[name]])
	return out


## The median frame over HOLD seconds, after SETTLE: {fps, ms, worst, draws, tris}.
func _measure() -> Dictionary:
	await get_tree().create_timer(SETTLE, true, false, true).timeout
	_take_web_timing() # start the page's count here
	var t0 := Time.get_ticks_usec()
	var last := t0
	var spans := PackedFloat32Array()
	while last - t0 < HOLD * 1e6:
		await get_tree().process_frame
		var now := Time.get_ticks_usec()
		spans.append((now - last) / 1000.0)
		last = now
	spans.sort()
	var median: float = spans[spans.size() / 2]
	return {"fps": 1000.0 / maxf(median, 0.001), "ms": median, "worst": spans[-1], "split": _take_web_timing(),
		"draws": int(Performance.get_monitor(Performance.RENDER_TOTAL_DRAW_CALLS_IN_FRAME)),
		"tris": int(Performance.get_monitor(Performance.RENDER_TOTAL_PRIMITIVES_IN_FRAME))}


## Measures with `nodes` hidden, stopped (no _process, no physics), or both, and puts them back.
func _without(nodes: Array, hide: bool, stop: bool) -> Dictionary:
	var was := []
	for n in nodes:
		was.append([n.visible, n.process_mode])
		if hide:
			n.visible = false
		if stop:
			n.process_mode = Node.PROCESS_MODE_DISABLED
	var m: Dictionary = await _measure()
	for i in nodes.size():
		if is_instance_valid(nodes[i]):
			nodes[i].visible = was[i][0]
			nodes[i].process_mode = was[i][1]
	return m


func run() -> void:
	if _busy:
		return
	_busy = true
	_button.disabled = true
	_panel.visible = false
	var scene := get_tree().current_scene
	var root := get_tree().root
	var layers := _layers(scene)
	var rows := [] # [name, measurement]
	var steps := layers.size() + 8
	# (the console lines let a test bench time each row from outside: builds/web/tools/probe_check.cjs)
	var progress := func(name: String) -> void:
		_stats.text = "Probe %d of %d: %s" % [rows.size() + 1, steps, name]
		print("PROBE ROW ", name)
	var sizes := PackedStringArray()
	for l in layers:
		sizes.append("%s %d" % [l[0], l[1].size()])
	print("PROBE LAYERS ", ", ".join(sizes))
	progress.call("as it is")
	var first: Dictionary = await _measure()
	rows.append(["as it is (start)", first])
	for l in layers:
		progress.call("without " + l[0])
		# Monsters and nests think as well as show: without them means neither.
		rows.append(["without " + l[0], await _without(l[1], true, l[0] == "monsters and nests")])
		if l[0] == "monsters and nests":
			progress.call("monsters frozen, still drawn")
			rows.append(["monsters frozen, still drawn", await _without(l[1], false, true)])
	# The candy's outline is a second pass of the candy material, not a node of its own.
	progress.call("without candy outlines")
	var passes := {}
	for field in scene.find_children("*", "CandyField", true, false):
		for c in field.get_children():
			if c is MultiMeshInstance3D and c.material_override and c.material_override.next_pass:
				passes[c.material_override] = c.material_override.next_pass
	for m in passes:
		m.next_pass = null
	rows.append(["without candy outlines", await _measure()])
	for m in passes:
		m.next_pass = passes[m]
	progress.call("3D at a quarter scale")
	var was_scale := root.scaling_3d_scale
	root.scaling_3d_scale = 0.25
	rows.append(["3D at a quarter scale", await _measure()])
	progress.call("3D at full scale")
	root.scaling_3d_scale = 1.0
	rows.append(["3D at full scale", await _measure()])
	root.scaling_3d_scale = was_scale
	progress.call("no 3D at all")
	var solids := []
	for c in scene.get_children():
		if c is Node3D:
			solids.append(c)
	rows.append(["no 3D at all", await _without(solids, true, false)])
	# Everything drawn, nothing thinking: what the game's own code and physics cost each frame.
	progress.call("game paused, all drawn")
	var was_paused := get_tree().paused
	get_tree().paused = true
	rows.append(["game paused, all drawn", await _measure()])
	get_tree().paused = was_paused
	progress.call("as it is")
	var last: Dictionary = await _measure()
	rows.append(["as it is (end)", last])
	print("PROBE ROW done")
	var base: float = (first.fps + last.fps) * 0.5
	var lines := PackedStringArray()
	for r in rows:
		var m: Dictionary = r[1]
		# A browser draws no faster than the display: a row at 60 (or 120) may hide a bigger gain.
		var cap := " (display's rate)" if absf(m.fps - 60.0) < 1.8 or absf(m.fps - 120.0) < 3.6 else ""
		var time := "%.1f ms, slowest %.0f" % [m.ms, m.worst]
		if not m.split.is_empty():
			time = "code %.1f + GPU wait %.1f + rest %.1f ms" % [m.split[0] - m.split[1], m.split[1], maxf(m.split[2] - m.split[0], 0.0)]
		lines.append("%s:  %.1f fps (%+.1f)%s  ·  %s  ·  %d draws  ·  %dk tris" % [
			r[0], m.fps, m.fps - base, cap, time, m.draws, roundi(m.tris / 1000.0)])
	if absf(first.fps - 60.0) < 1.8 and absf(last.fps - 60.0) < 1.8:
		lines.append("This spot already runs at the display's rate: " + ("compare the code and GPU wait times, not the frame rates (the rest is spare time here)." if _web_timing else "the rows cannot show what a layer costs here."))
	lines.append("3D scale %d%%  ·  view %d × %d  ·  tap to close" % [roundi(was_scale * 100.0), root.size.x, root.size.y])
	results = "\n".join(lines)
	print("PROBE\n", results)
	_table.text = results
	_panel.visible = true
	_button.disabled = false
	_busy = false
