extends SceneTree
## Run from the repo root with Godot --path game --script ../tools/test_touch.gd -- --seed=101

func _initialize() -> void:
	run.call_deferred()


func contact(id: int, p: Vector2, down := true) -> void:
	var e := InputEventScreenTouch.new()
	e.index = id
	e.position = p
	e.pressed = down
	root.push_input(e, true)


func drag(id: int, p: Vector2, delta: Vector2) -> void:
	var e := InputEventScreenDrag.new()
	e.index = id
	e.position = p
	e.relative = delta
	root.push_input(e, true)


func run() -> void:
	change_scene_to_file("res://scenes/main.tscn")
	await scene_changed
	for i in 40:
		await process_frame
	var hud = current_scene.get_node("HUD")
	var pad = hud._touch
	var cam := root.get_camera_3d()
	var start := Vector2(325, 740)
	var look := Vector2(1210, 500)
	assert(pad.active and not Input.emulate_mouse_from_touch)
	# Start looking first. Simulate a browser reporting the second finger's
	# displacement as the first finger's relative motion.
	contact(4, look)
	var held := look + Vector2(70, 0)
	drag(4, held, held - look)
	for i in 3:
		await process_frame
	var facing := cam.global_basis
	contact(7, start)
	drag(7, start + Vector2(120,0), Vector2(120,0))
	drag(4, held, held - start)
	assert(Input.is_action_pressed("move_right"))
	await process_frame
	assert(cam.global_basis.is_equal_approx(facing))
	contact(7, start, false)
	drag(4, held + Vector2(8,0), start - held)
	await process_frame
	var angle := facing.get_rotation_quaternion().angle_to(cam.global_basis.get_rotation_quaternion())
	assert(angle > 0.001 and angle < 0.06)
	contact(4, held, false)
	contact(0, start)
	assert(pad.origin == start and not Input.is_action_pressed("attack"))
	drag(0, start + Vector2(0,-155), Vector2(0,-155))
	assert(Input.is_action_pressed("move_forward"))
	contact(1, look)
	var before := cam.global_basis
	drag(1, look + Vector2(80,40), Vector2(80,40))
	contact(2, pad.buttons.jump[0])
	assert(Input.is_action_pressed("jump") and not Input.is_action_pressed("attack"))
	for i in 5:
		await process_frame
	assert(not cam.global_basis.is_equal_approx(before))
	var after := cam.global_basis
	for i in 4:
		await process_frame
	assert(cam.global_basis.is_equal_approx(after))
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--shot="):
			await RenderingServer.frame_post_draw
			root.get_texture().get_image().save_png(arg.trim_prefix("--shot="))
	contact(2, look, false)
	assert(not Input.is_action_pressed("jump") and Input.is_action_pressed("move_forward"))
	contact(1, start, false)
	contact(0, look, false)
	assert(not Input.is_action_pressed("move_forward"))
	for action in pad.buttons:
		contact(3, pad.buttons[action][0])
		assert(Input.is_action_pressed(action))
		contact(3, start, false)
		assert(not Input.is_action_pressed(action))
	contact(0, start)
	drag(0, start + Vector2(150,0), Vector2(150,0))
	contact(1, pad.buttons.attack[0])
	pad.set_playing(false)
	assert(pad.fingers.is_empty() and not Input.is_action_pressed("move_right") and not Input.is_action_pressed("attack"))
	assert(Input.emulate_mouse_from_touch)
	print("TOUCH PASS")
	quit()
