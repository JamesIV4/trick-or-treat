extends SceneTree
## Compatibility renderer smoke test. Run with --script ../tools/test_mobile_rendering.gd
## -- --seed=101 --mobile-profile. Optionally supply --output=<directory> for captures.
var output := ""

func _initialize() -> void:
	run.call_deferred()


func capture(label: String) -> void:
	if not output.is_empty():
		await RenderingServer.frame_post_draw
		root.get_texture().get_image().save_png(output.path_join("mobile-" + label + ".png"))


func run() -> void:
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--output="):
			output = arg.trim_prefix("--output=")
	change_scene_to_file("res://scenes/main.tscn")
	await scene_changed
	var settings = root.get_node("Settings")
	assert(settings._mobile_display)
	# Scripted runs bypass saved preferences. Never write settings during a test.
	settings._cfg.set_value("display", "window_mode", 2)
	settings._cfg.set_value("display", "resolution", "1600x900")
	settings._apply_display()
	settings._apply_scene()
	assert(root.scaling_3d_scale == 0.5)
	assert(not current_scene.get_node("Moon").shadow_enabled)
	assert(root.get_camera_3d().far < 100)
	var hud = current_scene.get_node("HUD")
	hud._touch.enabled = true
	for i in 90:
		await process_frame
	print("PROF mobile calls=", Performance.get_monitor(Performance.RENDER_TOTAL_DRAW_CALLS_IN_FRAME),
		" primitives=", Performance.get_monitor(Performance.RENDER_TOTAL_PRIMITIVES_IN_FRAME),
		" objects=", Performance.get_monitor(Performance.RENDER_TOTAL_OBJECTS_IN_FRAME),
		" scale=", root.scaling_3d_scale)
	var total := 0
	var drawn := 0
	for node in current_scene.find_children("*", "MultiMeshInstance3D", true, false):
		if node.is_visible_in_tree() and "/CandyField/Candy" in str(node.get_path()):
			total += node.multimesh.instance_count
			drawn += node.multimesh.visible_instance_count
	print("PROF candy ", drawn, "/", total)
	assert(drawn > 0 and drawn < total)
	await capture("world")
	for tab in ["Display", "Graphics"]:
		assert(settings.rows(tab)[0].key == "resolution_scale")
		hud._options_tab = hud.OPTION_TABS.find(tab)
		hud._build_options()
		for i in 5:
			await process_frame
		var visible_label := false
		for label in hud._menu.find_children("*", "Label", true, false):
			if label.text == "Resolution Scale" and label.is_visible_in_tree() and root.get_visible_rect().encloses(label.get_global_rect()):
				visible_label = true
		assert(visible_label)
		await capture(tab)
	settings._cfg.set_value("display", "resolution_scale", 0.75)
	settings._apply_display()
	assert(root.scaling_3d_scale == 0.75)
	print("PROF mobile checks passed")
	quit()
