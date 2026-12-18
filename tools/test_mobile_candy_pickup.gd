extends SceneTree
## Phones draw candy from compact lists that are remade as the camera moves and turns
## (CandyField::update_draw_slots). This plays the review bot on the phone profile and checks, every
## frame, what those lists hold while candy is being picked up:
##   - a beam (the column of light under a piece) with no piece above it: a stray light;
##   - the same piece drawn twice;
##   - a piece or beam far larger than any is meant to be.
## Each is reported with where it is on screen (0,0 top left to 1,1 bottom right).
##   --fixed-fps 46 --rendering-method gl_compatibility --script ../tools/test_mobile_candy_pickup.gd
##   -- --seed=101 --mobile-profile --trick-or-treat --autopilot=120
func _initialize() -> void:
	run.call_deferred()


func run() -> void:
	var seconds := 60.0
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--autopilot="):
			seconds = float(a.trim_prefix("--autopilot="))
	change_scene_to_file("res://scenes/main.tscn")
	await scene_changed
	var scene := current_scene
	var settings = root.get_node("Settings")
	assert(settings._mobile_display)
	settings._apply_resolution_scale()
	settings._apply_scene()
	var frame := 0
	var found := {"stray beam": 0, "piece drawn twice": 0, "oversized": 0}
	var printed := 0
	var frames_with := 0
	var picked_before := 0
	var fields: Array[Node] = []
	while frame < int((seconds - 2.0) * 46):
		await process_frame
		Engine.time_scale = 1.0
		frame += 1
		if frame < 46 * 12:
			continue
		if frame % 46 == 0 or fields.is_empty():
			fields = scene.find_children("*", "CandyField", true, false)
		var cam := root.get_camera_3d()
		var view := Vector2(root.get_visible_rect().size)
		var picked := 0
		var bad_frame := false
		for field in fields:
			if not is_instance_valid(field) or not field.is_visible_in_tree():
				continue
			picked += field.collected()
			var pieces: Array[Vector3] = []
			var slot_of := [] # where each piece sits: [kind, slot, of how many drawn]
			var beams := []
			for c in field.get_children():
				if not (c is MultiMeshInstance3D):
					continue
				var mm: MultiMesh = c.multimesh
				var n: int = mm.visible_instance_count if mm.visible_instance_count >= 0 else mm.instance_count
				var is_beams := str(c.name) == "Beams"
				for i in n:
					var t := mm.get_instance_transform(i)
					var size := t.basis.x.length()
					if size < 0.01:
						continue
					var p: Vector3 = c.global_transform * t.origin
					if is_beams:
						var col := mm.get_instance_color(i)
						if maxf(col.r, maxf(col.g, col.b)) > 0.02:
							beams.append([p, size])
					else:
						pieces.append(p)
						slot_of.append([str(c.name), i, n])
					if size > (1.2 if is_beams else 2.2):
						found["oversized"] += 1
						bad_frame = true
						if printed < 30:
							printed += 1
							print("PICKUP frame %d: oversized %s, size %.2f at %s" % [frame, "beam" if is_beams else "piece", size, str(p.snapped(Vector3.ONE * 0.1))])
			var seen := {}
			for pi in pieces.size():
				var p := pieces[pi]
				var k := Vector3i((p * 50.0).round())
				# (two pieces of different kinds meet at the bucket as they are picked up: only the same kind counts)
				if seen.has(k) and slot_of[seen[k]][0] == slot_of[pi][0]:
					found["piece drawn twice"] += 1
					bad_frame = true
					if printed < 30:
						printed += 1
						print("PICKUP frame %d: piece drawn twice at %s: %s and %s, kid %.1f m away" % [frame, str(p.snapped(Vector3.ONE * 0.01)), str(slot_of[seen[k]]), str(slot_of[pi]),
							p.distance_to(scene.get_node("Player").global_position)])
				seen[k] = pi
			for b in beams:
				var want: Vector3 = b[0] + Vector3(0, 0.76, 0)
				var has := false
				for p in pieces:
					if p.distance_squared_to(want) < 0.09:
						has = true
						break
				if not has:
					found["stray beam"] += 1
					bad_frame = true
					if printed < 30:
						printed += 1
						var s := cam.unproject_position(want) / view
						print("PICKUP frame %d: beam with no piece at %s, on screen (%.2f, %.2f)%s, %.1f m from the camera, width %.2f" % [
							frame, str(want.snapped(Vector3.ONE * 0.1)), s.x, s.y, " behind the camera" if cam.is_position_behind(want) else "",
							want.distance_to(cam.global_position), b[1]])
		frames_with += int(bad_frame)
		picked_before = maxi(picked_before, picked)
	print("PICKUP frames checked %d, candy collected %d | stray beams %d, pieces drawn twice %d, oversized %d | frames with any %d" % [
		frame - 46 * 12, picked_before, found["stray beam"], found["piece drawn twice"], found["oversized"], frames_with])
	print("PICKUP PASS" if frames_with == 0 and picked_before > 20 else "PICKUP FAIL")
	quit()
