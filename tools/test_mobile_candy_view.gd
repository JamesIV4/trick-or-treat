extends SceneTree
## Phones draw only the candy in view (CandyField::update_draw_slots). This checks nothing in view is
## left out, against the desktop's buffers, which hold every piece. Two runs of the same seed:
##   1. --script ../tools/test_mobile_candy_view.gd -- --seed=101 --candy-dump=<file>
##   2. --rendering-method gl_compatibility --script ../tools/test_mobile_candy_view.gd
##      -- --seed=101 --mobile-profile --candy-check=<file>
## Run 2 stands the camera at the spawn and at two other places, looks round in steps and in one fast
## continuous turn, glides along, then backs away, rises, sinks and sidesteps, and each frame expects every
## piece that is in view and within 38.5 m to be drawn (pieces come in between 39 and 40 m: the list is made
## again every metre the camera moves).
var scene: Node


func _initialize() -> void:
	run.call_deferred()


func frames(n: int) -> void:
	for i in n:
		await process_frame


## Every piece the candy MultiMeshes hold with a size (global positions).
func drawn() -> Array[Vector3]:
	var out: Array[Vector3] = []
	for field in scene.find_children("*", "CandyField", true, false):
		if not field.is_visible_in_tree():
			continue
		for c in field.get_children():
			if not (c is MultiMeshInstance3D) or str(c.name) == "Beams":
				continue
			var mm: MultiMesh = c.multimesh
			var n: int = mm.visible_instance_count if mm.visible_instance_count >= 0 else mm.instance_count
			for i in n:
				var t := mm.get_instance_transform(i)
				if t.basis.x.length() > 0.01:
					out.append(c.global_transform * t.origin)
	return out


func key(p: Vector3) -> Vector3i:
	return Vector3i((p * 10.0).round())


func run() -> void:
	var dump := ""
	var check := ""
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--candy-dump="):
			dump = a.trim_prefix("--candy-dump=")
		elif a.begins_with("--candy-check="):
			check = a.trim_prefix("--candy-check=")
	change_scene_to_file("res://scenes/main.tscn")
	await scene_changed
	scene = current_scene
	await frames(700)
	var player: Node3D = scene.get_node("Player")
	if dump != "":
		var rows := []
		for p in drawn():
			rows.append([p.x, p.y, p.z])
		var f := FileAccess.open(dump, FileAccess.WRITE)
		f.store_string(JSON.stringify(rows))
		f.close()
		print("CANDY VIEW dumped ", rows.size(), " pieces")
		quit()
		return
	var settings = root.get_node("Settings")
	assert(settings._mobile_display)
	settings._apply_resolution_scale()
	settings._apply_scene()
	var ref: Array[Vector3] = []
	for r in JSON.parse_string(FileAccess.get_file_as_string(check)):
		ref.append(Vector3(r[0], r[1], r[2]))
	assert(ref.size() > 100)
	var game_cam := root.get_camera_3d()
	var cam := Camera3D.new()
	cam.fov = game_cam.fov
	cam.near = game_cam.near
	cam.far = game_cam.far
	scene.add_child(cam)
	cam.make_current()
	var home: Vector3 = player.global_position
	# (a Dictionary: a lambda gets its own copy of a plain number)
	var s := {"missing": 0, "checks": 0, "most": 0, "drawn": 0, "near": 0, "poses": 0}
	# One frame's check: `at` is where the camera stood for the frame just drawn.
	var verify := func(label: String) -> void:
		var have := {}
		var d := drawn()
		for p in d:
			have[key(p)] = true
		var in_view := 0
		var near := 0
		for p in ref:
			if p.distance_to(player.global_position) < 8.0:
				continue # the kid's magnet takes these
			var dist := p.distance_to(cam.global_position)
			near += int(dist < 40.0)
			if dist < 38.5 and cam.is_position_in_frustum(p):
				in_view += 1
				s.checks += 1
				if not have.has(key(p)):
					s.missing += 1
					s[label.get_slice(" ", 0) + " missing"] = s.get(label.get_slice(" ", 0) + " missing", 0) + 1
					if s.missing <= 8:
						print("CANDY VIEW MISSING ", label, " piece at ", p, " ", snappedf(dist, 0.1), " m from the camera")
		s.most = maxi(s.most, in_view)
		s.drawn += d.size()
		s.near += near
		s.poses += 1
	# How often the draw lists are made again, and what that takes (CandyField.draw_list_stats).
	var field: Node = scene.find_children("*", "CandyField", true, false)[0]
	var cost := {"turn": Vector3i.ZERO, "walk": Vector3i.ZERO} # remakes, microseconds, frames
	for spot in [home, home + Vector3(30, 0, 22), home + Vector3(-45, 0, 40)]:
		# looking round in steps (each a cut: the list is remade for the new view)
		for i in 16:
			var yaw := TAU * i / 16
			cam.global_position = spot + Vector3(-sin(yaw) * 8.2, 5.6, -cos(yaw) * 8.2)
			cam.look_at(spot + Vector3(0, 1, 0))
			await frames(2)
			verify.call("step %d" % i)
		# one fast continuous turn, 6 degrees a frame, pitching up and down as it goes
		var before: Vector2i = field.draw_list_stats()
		for i in 150:
			var yaw := deg_to_rad(6.0 * i)
			var up := 5.6 + 3.0 * sin(i * 0.21)
			cam.global_position = spot + Vector3(-sin(yaw) * 8.2, up, -cos(yaw) * 8.2)
			cam.look_at(spot + Vector3(0, 1, 0))
			await process_frame # the frame is drawn for this pose; the next signal comes after it
			verify.call("turn %d" % i)
		var after: Vector2i = field.draw_list_stats()
		cost.turn += Vector3i(after.x - before.x, after.y - before.y, 150)
		# and walking: the camera gliding 0.4 m a frame along a street-sized path
		for i in 120:
			cam.global_position = spot + Vector3(0.4 * i - 24.0, 5.6, -8.2 + 6.0 * sin(i * 0.05))
			cam.look_at(cam.global_position + Vector3(sin(i * 0.03), -0.55, 1.0))
			await process_frame
			verify.call("walk %d" % i)
		var done: Vector2i = field.draw_list_stats()
		cost.walk += Vector3i(done.x - after.x, done.y - after.y, 120)
		# backing away, rising, sinking and sidestepping without turning, 0.3 m a frame (a fast run or the
		# car, with the camera pulling back): pieces come into view at the bottom and sides of the screen
		for k in 4:
			var yaw := TAU * k / 4 + 0.4
			var forward := Vector3(sin(yaw), -0.6, cos(yaw)).normalized()
			var side := forward.cross(Vector3.UP).normalized()
			var start: Vector3 = spot - Vector3(sin(yaw), 0, cos(yaw)) * 8.2 + Vector3(0, 5.6, 0)
			var moves := {"back": -Vector3(sin(yaw), 0, cos(yaw)), "up": Vector3.UP, "down and back": (Vector3.DOWN * 0.4 - Vector3(sin(yaw), 0, cos(yaw))).normalized(), "sideways": side}
			for name in moves:
				cam.global_position = start + (Vector3(0, 7, 0) if name == "down and back" else Vector3.ZERO)
				cam.look_at(cam.global_position + forward)
				await frames(2)
				for i in 70:
					cam.global_position += moves[name] * 0.3
					await process_frame
					verify.call("moving " + name)
	for phase in cost:
		var c: Vector3i = cost[phase]
		print("CANDY VIEW %s: lists remade %d times in %d frames, %.0f microseconds each, %.4f ms a frame" % [phase, c.x, c.z, float(c.y) / maxf(c.x, 1), c.y / 1000.0 / c.z])
	print("CANDY VIEW poses=%d checks=%d missing=%d | most in view at once %d | drawn a frame %.0f of %.0f within 40 m (%.0f%%)" % [
		s.poses, s.checks, s.missing, s.most, float(s.drawn) / s.poses, float(s.near) / s.poses, 100.0 * s.drawn / maxf(s.near, 1.0)])
	for k in s:
		if str(k).ends_with(" missing"):
			print("CANDY VIEW   ", k, ": ", s[k])
	print("CANDY VIEW PASS" if s.missing == 0 and s.checks > 1000 else "CANDY VIEW FAIL")
	quit()
