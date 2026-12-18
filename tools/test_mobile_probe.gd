extends SceneTree
## The on-device scene probe (game/scripts/mobile_probe.gd), run on a desktop:
##   --rendering-method gl_compatibility --script ../tools/test_mobile_probe.gd
##   -- --seed=101 --mobile-profile --mobile-probe [--output=<directory>]
## Presses "Run probe", waits for the table, and checks every layer was found, hidden (its row draws
## less) and put back (the last row draws what the first did).
func _initialize() -> void:
	run.call_deferred()


func run() -> void:
	var output := ""
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--output="):
			output = arg.trim_prefix("--output=")
	change_scene_to_file("res://scenes/main.tscn")
	await scene_changed
	var settings = root.get_node("Settings")
	settings._apply_resolution_scale()
	settings._apply_scene()
	for i in 700:
		await process_frame
	var probe: CanvasLayer = null
	for c in root.get_children():
		if c.get_script() and str(c.get_script().resource_path).ends_with("mobile_probe.gd"):
			probe = c
	if probe == null or probe.get_index() != root.get_child_count() - 1:
		print("PROBE TEST FAIL: the probe is missing or not the last node under the root")
		quit()
		return
	if output != "":
		await RenderingServer.frame_post_draw
		root.get_texture().get_image().save_png(output.path_join("probe-idle.png"))
	# A finger tap during play, as on a phone: the touch controls are live and taps make no mouse clicks.
	var hud = current_scene.get_node("HUD")
	var playing: bool = hud._touch.active and not Input.emulate_mouse_from_touch
	var tap := InputEventScreenTouch.new()
	tap.index = 0
	# (parsed events are in window pixels; the button's rectangle is in the stretched canvas's units)
	tap.position = root.get_final_transform() * probe._button.get_global_rect().get_center()
	tap.pressed = true
	Input.parse_input_event(tap)
	for i in 3:
		await process_frame
	var lift := InputEventScreenTouch.new()
	lift.index = 0
	lift.position = tap.position
	lift.pressed = false
	Input.parse_input_event(lift)
	for i in 20:
		await process_frame
	if not playing or not probe._busy:
		print("PROBE TEST FAIL: touch controls live=", playing, ", the tap started the probe=", probe._busy, " tap at ", tap.position, " button ", probe._button.get_global_rect(), " fingers ", hud._touch.fingers)
		quit()
		return
	if hud._touch.fingers.size() > 0:
		print("PROBE TEST FAIL: the tap also reached the touch controls: ", hud._touch.fingers)
		quit()
		return
	while probe.results == "":
		await process_frame
	for i in 5:
		await process_frame
	if output != "":
		await RenderingServer.frame_post_draw
		root.get_texture().get_image().save_png(output.path_join("probe-results.png"))
	var rows: PackedStringArray = probe.results.split("\n")
	var draws := {}
	var tris := {}
	for r in rows:
		var m := RegEx.create_from_string("^(.*):  .*·  (\\d+) draws  ·  (\\d+)k tris$").search(r)
		if m:
			draws[m.get_string(1)] = int(m.get_string(2))
			tris[m.get_string(1)] = int(m.get_string(3))
	var ok := draws.size() >= 19
	for name in ["without trees, yard props and doors", "without candy", "without houses", "without street", "without grass, strings and leaves",
			"without lights", "without monsters and nests", "without hills and forest", "without sky", "without player", "without screen effects",
			"without HUD", "monsters frozen, still drawn", "without candy outlines", "3D at a quarter scale", "3D at full scale", "no 3D at all", "game paused, all drawn"]:
		if not draws.has(name):
			print("PROBE TEST no row: ", name)
			ok = false
	var start: int = draws.get("as it is (start)", 0)
	var end: int = draws.get("as it is (end)", -1000)
	for name in ["without trees, yard props and doors", "without candy", "without houses", "without player", "without HUD", "without candy outlines", "no 3D at all"]:
		if draws.get(name, start) >= start - 3:
			print("PROBE TEST nothing hidden: ", name, " draws ", draws.get(name, -1), " of ", start)
			ok = false
	if absi(end - start) > 12 or absf(tris.get("as it is (end)", 0) - tris.get("as it is (start)", 1)) > 40:
		print("PROBE TEST the scene did not come back: draws ", start, " -> ", end)
		ok = false
	print("PROBE TEST ", "PASS" if ok else "FAIL", " rows=", draws.size())
	quit()
