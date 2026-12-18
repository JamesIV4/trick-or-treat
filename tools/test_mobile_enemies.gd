extends SceneTree
## Run with TOT_MONSTER_TEST=skeleton,6,15 and --fixed-fps 60
## --script ../tools/test_mobile_enemies.gd -- --seed=101 --mobile-profile
func _initialize() -> void:
	run.call_deferred()


func run() -> void:
	change_scene_to_file("res://scenes/main.tscn")
	await scene_changed
	for i in 400:
		await process_frame
	var enemies := get_nodes_in_group("mobile_monsters")
	assert(enemies.size() == 6)
	var active := 0
	for m in enemies:
		assert(m.find_children("*", "MeshInstance3D", true, false).size() == 1)
		assert(m.find_child("MobileBody", true, false) != null)
		if m.is_physics_processing():
			active += 1
	assert(active == 6)
	print("MOBILE ENEMIES PASS active=", active)
	quit()
