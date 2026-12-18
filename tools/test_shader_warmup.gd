extends SceneTree
## Run on a rendered mobile profile with --capture-view=menu --mobile-profile.
func _initialize() -> void:
	run.call_deferred()


func run() -> void:
	change_scene_to_file("res://scenes/main.tscn")
	await scene_changed
	var hud = current_scene.get_node("HUD")
	var settings = root.get_node("Settings")
	settings._apply_resolution_scale()
	settings._apply_scene()
	for i in 5:
		await process_frame
	assert(hud._menu_kind == "main")
	hud._close_menu(false)
	hud._start_night(1)
	assert(hud._warmup != null)
	var drew_samples := false
	for i in 20:
		await process_frame
		if hud._warmup and is_instance_valid(hud._warmup._samples):
			drew_samples = hud._warmup._samples.get_child_count() >= 7
			print("WARMUP samples ", hud._warmup._samples.get_child_count())
		if hud._warmed:
			break
	assert(drew_samples and hud._warmed and not paused)
	for i in 6:
		await process_frame
	assert(hud._touch.active)
	print("WARMUP PASS")
	quit()
